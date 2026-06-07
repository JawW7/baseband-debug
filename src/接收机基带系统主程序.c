//*****************************************************************************
//
// TM4C123 基带接收机主程序
// 软件链路：ADC采样 -> 匹配滤波 -> 码元分界检测 -> 位同步恢复 -> 采样判决 -> 差分译码
//
//*****************************************************************************

#include <stdint.h>
#include <stdbool.h>
#include "inc/hw_ints.h"
#include "inc/hw_memmap.h"
#include "driverlib/adc.h"
#include "driverlib/debug.h"
#include "driverlib/fpu.h"
#include "driverlib/gpio.h"
#include "driverlib/interrupt.h"
#include "driverlib/rom_map.h"
#include "driverlib/sysctl.h"
#include "driverlib/timer.h"

//*****************************************************************************
// 配置区
//*****************************************************************************
#define SYSTEM_CLOCK_HZ              80000000UL
#define FB_HZ                        1000UL
#define OVERSAMPLE_N                 80U

#define ADC_CENTER_CODE              2048
#define ADC_MAX_CODE                 4095U
#define ADC_FULL_SCALE_CODE          4096U

#define EDGE_HIGH_THR                ((int16_t)(ADC_FULL_SCALE_CODE / 12U))
#define EDGE_LOW_THR                 (-(int16_t)(ADC_FULL_SCALE_CODE / 12U))
#define EDGE_PULSE_TICKS             2U
#define PHASE_DEADBAND_TICKS         2U

#define DAC_MONITOR_RAW_ADC          0U
#define DAC_MONITOR_MATCHED_FILTER   1U
#define DAC_MONITOR_EDGE_PULSE       2U
#define DAC_MONITOR_BCLK             3U
#define DAC_MONITOR_DECISION         4U
#define DAC_MONITOR_SEL              DAC_MONITOR_MATCHED_FILTER

#define ENABLE_ISR_PROBE             1U

#if (FB_HZ == 0U)
#error "FB_HZ must be non-zero."
#endif

#if ((OVERSAMPLE_N % 2U) != 0U)
#error "OVERSAMPLE_N must be an even number."
#endif

//*****************************************************************************
// 引脚定义
// 原理图核对结果：
// PE1/AIN2  : ADC输入
// PE2       : BCLK-OUT
// PA2       : DECISION-OUT
// PA3       : DECODER-OUT
// PD0~PD3   : DAC7611
// PF2       : ISR耗时观测探针
//*****************************************************************************
#define DAC_GPIO_BASE                GPIO_PORTD_BASE
#define DAC_CS_PIN                   GPIO_PIN_0
#define DAC_CLK_PIN                  GPIO_PIN_1
#define DAC_SDI_PIN                  GPIO_PIN_2
#define DAC_LD_PIN                   GPIO_PIN_3

#define BCLK_GPIO_BASE               GPIO_PORTE_BASE
#define BCLK_GPIO_PIN                GPIO_PIN_2

#define DECISION_GPIO_BASE           GPIO_PORTA_BASE
#define DECISION_GPIO_PIN            GPIO_PIN_2

#define DECODER_GPIO_BASE            GPIO_PORTA_BASE
#define DECODER_GPIO_PIN             GPIO_PIN_3

#define ISR_PROBE_GPIO_BASE          GPIO_PORTF_BASE
#define ISR_PROBE_GPIO_PIN           GPIO_PIN_2

//*****************************************************************************
// DAC7611 操作宏
//*****************************************************************************
#define CLK_L                        GPIOPinWrite(DAC_GPIO_BASE, DAC_CLK_PIN, 0U)
#define CLK_H                        GPIOPinWrite(DAC_GPIO_BASE, DAC_CLK_PIN, DAC_CLK_PIN)
#define SDI_L                        GPIOPinWrite(DAC_GPIO_BASE, DAC_SDI_PIN, 0U)
#define SDI_H                        GPIOPinWrite(DAC_GPIO_BASE, DAC_SDI_PIN, DAC_SDI_PIN)
#define CS_L                         GPIOPinWrite(DAC_GPIO_BASE, DAC_CS_PIN, 0U)
#define CS_H                         GPIOPinWrite(DAC_GPIO_BASE, DAC_CS_PIN, DAC_CS_PIN)
#define LD_L                         GPIOPinWrite(DAC_GPIO_BASE, DAC_LD_PIN, 0U)
#define LD_H                         GPIOPinWrite(DAC_GPIO_BASE, DAC_LD_PIN, DAC_LD_PIN)

#if ENABLE_ISR_PROBE
#define ISR_PROBE_L                  GPIOPinWrite(ISR_PROBE_GPIO_BASE, ISR_PROBE_GPIO_PIN, 0U)
#define ISR_PROBE_H                  GPIOPinWrite(ISR_PROBE_GPIO_BASE, ISR_PROBE_GPIO_PIN, ISR_PROBE_GPIO_PIN)
#else
#define ISR_PROBE_L
#define ISR_PROBE_H
#endif

//*****************************************************************************
// 函数声明
//*****************************************************************************
void BoardInit(void);
void ADCInit(void);
void TimerInit(void);
void DAC7611_Write(uint16_t dac12);
void ProcessSample(uint16_t adc_raw);
int16_t MatchedFilter_Update(int16_t x);
bool EdgeDetector_Update(int16_t y);
bool ClockRecovery_Update(bool edge_pulse);
void DecisionDecode_Update(int16_t y, bool sample_strobe);

static void DigitalOutputsInitState(void);
static void TriggerNextADC(void);
static uint16_t ClampToDac12(int32_t code);
static uint16_t SelectDacMonitorCode(void);

//*****************************************************************************
// 全局状态
//*****************************************************************************
static int16_t g_filterBuffer[OVERSAMPLE_N];
static uint32_t g_filterIndex = 0U;
static int32_t g_filterSum = 0;

static volatile uint16_t g_lastAdcRaw = ADC_CENTER_CODE;
static volatile int16_t g_lastCenteredSample = 0;
static volatile int16_t g_lastFilteredSample = 0;
static volatile bool g_edgePulseActive = false;

static volatile bool g_edgeHighState = false;
static volatile uint32_t g_edgePulseCounter = 0U;

static volatile uint32_t g_phaseTick = 0U;
static volatile bool g_bclkState = true;

static volatile bool g_decisionBit = false;
static volatile bool g_prevDecisionBit = false;
static volatile bool g_decodedBit = false;

//*****************************************************************************
//
// The error routine that is called if the driver library encounters an error.
//
//*****************************************************************************
#ifdef DEBUG
void
__error__(char *pcFilename, uint32_t ui32Line)
{
}
#endif

//*****************************************************************************
// 定时器中断：先取上一次ADC结果，再启动下一次ADC
//*****************************************************************************
void
Timer0IntHandler(void)
{
    uint32_t adcValue = 0U;

    MAP_TimerIntClear(TIMER0_BASE, TIMER_TIMA_TIMEOUT);
    ISR_PROBE_L;

    if(MAP_ADCIntStatus(ADC0_BASE, 3, false))
    {
        MAP_ADCSequenceDataGet(ADC0_BASE, 3, &adcValue);
        MAP_ADCIntClear(ADC0_BASE, 3);
        ProcessSample((uint16_t)adcValue);
    }

    TriggerNextADC();
    ISR_PROBE_H;
}

//*****************************************************************************
// 板级初始化
//*****************************************************************************
void
BoardInit(void)
{
    MAP_FPULazyStackingEnable();

    MAP_SysCtlClockSet(SYSCTL_SYSDIV_2_5 | SYSCTL_USE_PLL | SYSCTL_OSC_MAIN |
                       SYSCTL_XTAL_16MHZ);

    MAP_SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOA);
    MAP_SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOD);
    MAP_SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOE);
#if ENABLE_ISR_PROBE
    MAP_SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOF);
#endif

    while(!MAP_SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOA))
    {
    }
    while(!MAP_SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOD))
    {
    }
    while(!MAP_SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOE))
    {
    }
#if ENABLE_ISR_PROBE
    while(!MAP_SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOF))
    {
    }
#endif

    MAP_GPIOPinTypeGPIOOutput(DAC_GPIO_BASE,
                              DAC_CS_PIN | DAC_CLK_PIN | DAC_SDI_PIN | DAC_LD_PIN);
    MAP_GPIOPinTypeGPIOOutput(BCLK_GPIO_BASE, BCLK_GPIO_PIN);
    MAP_GPIOPinTypeGPIOOutput(DECISION_GPIO_BASE, DECISION_GPIO_PIN | DECODER_GPIO_PIN);

#if ENABLE_ISR_PROBE
    MAP_GPIOPinTypeGPIOOutput(ISR_PROBE_GPIO_BASE, ISR_PROBE_GPIO_PIN);
    ISR_PROBE_H;
#endif

    CS_H;
    CLK_L;
    SDI_L;
    LD_L;

    DigitalOutputsInitState();
}

//*****************************************************************************
// ADC 初始化：ADC0 SS3, PE1/AIN2, 单次转换
//*****************************************************************************
void
ADCInit(void)
{
    MAP_SysCtlPeripheralEnable(SYSCTL_PERIPH_ADC0);
    while(!MAP_SysCtlPeripheralReady(SYSCTL_PERIPH_ADC0))
    {
    }

    MAP_GPIOPinTypeADC(GPIO_PORTE_BASE, GPIO_PIN_1);

    MAP_ADCSequenceDisable(ADC0_BASE, 3);
    MAP_ADCSequenceConfigure(ADC0_BASE, 3, ADC_TRIGGER_PROCESSOR, 0);
    MAP_ADCSequenceStepConfigure(ADC0_BASE, 3, 0,
                                 ADC_CTL_CH2 | ADC_CTL_IE | ADC_CTL_END);
    MAP_ADCIntClear(ADC0_BASE, 3);
    MAP_ADCSequenceEnable(ADC0_BASE, 3);
}

//*****************************************************************************
// 定时器初始化：统一采样节拍
//*****************************************************************************
void
TimerInit(void)
{
    uint32_t sampleRate = (uint32_t)(FB_HZ * OVERSAMPLE_N);
    uint32_t timerLoad = SYSTEM_CLOCK_HZ / sampleRate;

    if(timerLoad == 0U)
    {
        timerLoad = 1U;
    }

    MAP_SysCtlPeripheralEnable(SYSCTL_PERIPH_TIMER0);
    while(!MAP_SysCtlPeripheralReady(SYSCTL_PERIPH_TIMER0))
    {
    }

    MAP_TimerDisable(TIMER0_BASE, TIMER_A);
    MAP_TimerConfigure(TIMER0_BASE, TIMER_CFG_PERIODIC);
    MAP_TimerLoadSet(TIMER0_BASE, TIMER_A, timerLoad - 1U);
    MAP_TimerIntEnable(TIMER0_BASE, TIMER_TIMA_TIMEOUT);
    MAP_IntEnable(INT_TIMER0A);
}

//*****************************************************************************
// DAC7611 12bit 串行输出
//*****************************************************************************
void
DAC7611_Write(uint16_t dac12)
{
    uint32_t bitIndex;
    uint16_t shelter = 0x0800U;

    dac12 &= 0x0FFFU;

    CLK_L;
    LD_H;
    CS_L;

    for(bitIndex = 0U; bitIndex < 11U; bitIndex++)
    {
        if((dac12 & shelter) == 0U)
        {
            SDI_L;
        }
        else
        {
            SDI_H;
        }

        CLK_H;
        CLK_L;
        shelter >>= 1U;
    }

    if((dac12 & shelter) == 0U)
    {
        SDI_L;
    }
    else
    {
        SDI_H;
    }

    CLK_H;
    CS_H;
    LD_L;
}

//*****************************************************************************
// 单次样值处理主流程
//*****************************************************************************
void
ProcessSample(uint16_t adc_raw)
{
    int16_t centered;
    int16_t filtered;
    bool edgePulse;
    bool sampleStrobe;

    g_lastAdcRaw = (uint16_t)(adc_raw & 0x0FFFU);
    centered = (int16_t)g_lastAdcRaw - (int16_t)ADC_CENTER_CODE;
    g_lastCenteredSample = centered;

    filtered = MatchedFilter_Update(centered);
    g_lastFilteredSample = filtered;

    edgePulse = EdgeDetector_Update(filtered);
    g_edgePulseActive = edgePulse;

    sampleStrobe = ClockRecovery_Update(edgePulse);
    DecisionDecode_Update(filtered, sampleStrobe);

    DAC7611_Write(SelectDacMonitorCode());
}

//*****************************************************************************
// 长度为N的滑动平均匹配滤波器
//*****************************************************************************
int16_t
MatchedFilter_Update(int16_t x)
{
    g_filterSum -= g_filterBuffer[g_filterIndex];
    g_filterBuffer[g_filterIndex] = x;
    g_filterSum += x;

    g_filterIndex++;
    if(g_filterIndex >= OVERSAMPLE_N)
    {
        g_filterIndex = 0U;
    }

    return (int16_t)(g_filterSum / (int32_t)OVERSAMPLE_N);
}

//*****************************************************************************
// 双门限码元分界检测，输出拉宽后的边界脉冲
//*****************************************************************************
bool
EdgeDetector_Update(int16_t y)
{
    bool edgeDetected = false;

    if((!g_edgeHighState) && (y >= EDGE_HIGH_THR))
    {
        g_edgeHighState = true;
        edgeDetected = true;
    }
    else if(g_edgeHighState && (y <= EDGE_LOW_THR))
    {
        g_edgeHighState = false;
        edgeDetected = true;
    }

    if(edgeDetected)
    {
        g_edgePulseCounter = EDGE_PULSE_TICKS;
    }

    if(g_edgePulseCounter > 0U)
    {
        g_edgePulseCounter--;
        return true;
    }

    return false;
}

//*****************************************************************************
// 整数相位数字锁相
// 返回值为当前采样点是否命中判决时刻
//*****************************************************************************
bool
ClockRecovery_Update(bool edge_pulse)
{
    uint32_t advance = 1U;
    uint32_t halfPeriod = (OVERSAMPLE_N / 2U);
    uint32_t currentPhase = g_phaseTick;
    bool sampleStrobe = false;

    if(edge_pulse)
    {
        if((currentPhase > PHASE_DEADBAND_TICKS) &&
           (currentPhase < (halfPeriod - PHASE_DEADBAND_TICKS)))
        {
            advance = 0U;
        }
        else if((currentPhase > (halfPeriod + PHASE_DEADBAND_TICKS)) &&
                (currentPhase < (OVERSAMPLE_N - PHASE_DEADBAND_TICKS)))
        {
            advance = 2U;
        }
    }

    while(advance > 0U)
    {
        advance--;
        g_phaseTick++;

        if(g_phaseTick >= OVERSAMPLE_N)
        {
            g_phaseTick = 0U;
        }

        if(g_phaseTick == halfPeriod)
        {
            sampleStrobe = true;
        }
    }

    g_bclkState = (g_phaseTick < halfPeriod);
    GPIOPinWrite(BCLK_GPIO_BASE, BCLK_GPIO_PIN, g_bclkState ? BCLK_GPIO_PIN : 0U);

    return sampleStrobe;
}

//*****************************************************************************
// 采样判决与差分译码
//*****************************************************************************
void
DecisionDecode_Update(int16_t y, bool sample_strobe)
{
    if(sample_strobe)
    {
        g_decisionBit = (y >= 0);
        g_decodedBit = (g_decisionBit ^ g_prevDecisionBit);
        g_prevDecisionBit = g_decisionBit;
    }

    GPIOPinWrite(DECISION_GPIO_BASE, DECISION_GPIO_PIN,
                 g_decisionBit ? DECISION_GPIO_PIN : 0U);
    GPIOPinWrite(DECODER_GPIO_BASE, DECODER_GPIO_PIN,
                 g_decodedBit ? DECODER_GPIO_PIN : 0U);
}

//*****************************************************************************
// 初始数字输出状态
//*****************************************************************************
static void
DigitalOutputsInitState(void)
{
    g_phaseTick = 0U;
    g_bclkState = true;
    g_decisionBit = false;
    g_prevDecisionBit = false;
    g_decodedBit = false;

    GPIOPinWrite(BCLK_GPIO_BASE, BCLK_GPIO_PIN, BCLK_GPIO_PIN);
    GPIOPinWrite(DECISION_GPIO_BASE, DECISION_GPIO_PIN, 0U);
    GPIOPinWrite(DECODER_GPIO_BASE, DECODER_GPIO_PIN, 0U);
}

//*****************************************************************************
// 启动下一次 ADC
//*****************************************************************************
static void
TriggerNextADC(void)
{
    MAP_ADCProcessorTrigger(ADC0_BASE, 3);
}

//*****************************************************************************
// DAC 限幅
//*****************************************************************************
static uint16_t
ClampToDac12(int32_t code)
{
    if(code < 0)
    {
        code = 0;
    }
    else if(code > (int32_t)ADC_MAX_CODE)
    {
        code = (int32_t)ADC_MAX_CODE;
    }

    return (uint16_t)code;
}

//*****************************************************************************
// 调试波形选择
//*****************************************************************************
static uint16_t
SelectDacMonitorCode(void)
{
    switch(DAC_MONITOR_SEL)
    {
        case DAC_MONITOR_RAW_ADC:
            return g_lastAdcRaw;

        case DAC_MONITOR_EDGE_PULSE:
            return g_edgePulseActive ? ADC_MAX_CODE : 0U;

        case DAC_MONITOR_BCLK:
            return g_bclkState ? ADC_MAX_CODE : 0U;

        case DAC_MONITOR_DECISION:
            return g_decisionBit ? ADC_MAX_CODE : 0U;

        case DAC_MONITOR_MATCHED_FILTER:
        default:
            return ClampToDac12((int32_t)g_lastFilteredSample +
                                (int32_t)ADC_CENTER_CODE);
    }
}

//*****************************************************************************
// 主函数
//*****************************************************************************
int
main(void)
{
    BoardInit();
    ADCInit();
    TimerInit();

    TriggerNextADC();

    MAP_IntMasterEnable();
    MAP_TimerEnable(TIMER0_BASE, TIMER_A);

    while(1)
    {
    }
}
