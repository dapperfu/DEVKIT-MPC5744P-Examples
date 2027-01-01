/*
 * calibration.c - defaults of the calibrations, and the XCP records that put
 * every variable of calibration.h into the A2L file.
 * Implements: HIL-SRS-016
 */
#include "calibration.h"
#include "xcp.h"

/* XCP_CAL() and XCP_MEAS() declare the name once more, without a place for an
 * array size: arrays go by a type. A 64-bit counter does not fit in a DAQ
 * packet on classic CAN; read it with UPLOAD. */
typedef v_f32 v_f32_2[2];
typedef v_f32 v_f32_3[3];
typedef v_f32 v_f32_6[6];
typedef v_f32 v_f32_32[32];
typedef v_u16 v_u16_3[3];
typedef v_u32 v_u32_2[2];
typedef v_u32 v_u32_3[3];
typedef v_u32 v_u32_6[6];
typedef v_u32 v_u32_12[12];
typedef v_u64 v_u64_3[3];
typedef v_u64 v_u64_6[6];
typedef v_u8 v_u8_2[2];
typedef v_u8 v_u8_3[3];
typedef v_u8 v_u8_6[6];
typedef v_u8 v_u8_32[32];

/* ---- calibrations ---- */

v_u8 HIL_Enable = 1U;
v_u8 XCP_CAL(HIL_Enable);
/* 1: run the tests whenever the board gets armed */
v_u8 XCP_CAL(HIL_AutoStart);
/* 1 start, 2 stop, 3 clear, 4 apply CAN and UART settings; reads 0 once taken */
v_u8 XCP_CAL(HIL_Command);
/* 1: arm only with PE7 grounded too (needs its pull-up) */
v_u8 XCP_CAL(HIL_GroundSenseRequired);
/* bit n: run test n */
v_u32 HIL_TestSelect = 0xFFFFFFFFUL;
v_u32 XCP_CAL(HIL_TestSelect);
v_u32 HIL_SettleTime_ms = 80U;
v_u32 XCP_CAL(HIL_SettleTime_ms);
v_f32 HIL_FreqTolerance_pct = 0.5f;
v_f32 XCP_CAL(HIL_FreqTolerance_pct);
v_f32 HIL_DutyTolerance_pct = 0.5f;
v_f32 XCP_CAL(HIL_DutyTolerance_pct);
v_f32 HIL_AdcTolerance_V = 0.075f;
v_f32 XCP_CAL(HIL_AdcTolerance_V);
v_f32 HIL_AdcMatchTolerance_V = 0.025f;
v_f32 XCP_CAL(HIL_AdcMatchTolerance_V);

v_u8 Blink6_Enable = 1U;
v_u8 XCP_CAL(Blink6_Enable);
/* 0 off, 1 continuous, 2 blinking, 3 waveform */
v_u8 Blink6_Mode = 2U;
v_u8 XCP_CAL(Blink6_Mode);
v_u8_6 Blink6_ChannelEnable = { 1U, 1U, 1U, 1U, 1U, 1U };
v_u8_6 XCP_CAL(Blink6_ChannelEnable);
/* 0 active high, 1 active low */
v_u8_6 XCP_CAL(Blink6_Polarity);
/* 0 Blink6_Duty_pct, 1 sine, 2 square, 3 sawtooth */
v_u8_6 Blink6_WaveformSource = { 1U, 1U, 2U, 2U, 3U, 3U };
v_u8_6 XCP_CAL(Blink6_WaveformSource);
v_u32_3 Blink6_Frequency_Hz = { 1000U, 2000U, 4000U };
v_u32_3 XCP_CAL(Blink6_Frequency_Hz);
/* 0: A and B independent; else B is the complement of A */
v_u32_3 XCP_CAL(Blink6_Deadtime_ns);
v_f32_6 Blink6_Duty_pct = { 15.0f, 30.0f, 45.0f, 60.0f, 75.0f, 90.0f };
v_f32_6 XCP_CAL(Blink6_Duty_pct);
v_f32_6 XCP_CAL(Blink6_Phase_deg);
v_f32_6 Blink6_BlinkFrequency_Hz = { 0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f };
v_f32_6 XCP_CAL(Blink6_BlinkFrequency_Hz);

/* 1 inverts the output */
v_u8_3 XCP_CAL(GPIO_Polarity);
v_u32 GPIO_Settle_ms = 2U;
v_u32 XCP_CAL(GPIO_Settle_ms);

v_u8 XCP_CAL(ETIMER_FilterPeriod);
v_u8 XCP_CAL(ETIMER_FilterCount);
v_u32 ETIMER_Timeout_ms = 50U;
v_u32 XCP_CAL(ETIMER_Timeout_ms);

v_u8 ADC_SampleClocks = 64U;
v_u8 XCP_CAL(ADC_SampleClocks);
v_f32_2 ADC_Vref_V = { 3.3f, 3.3f };
v_f32_2 XCP_CAL(ADC_Vref_V);
v_f32_2 ADC_Gain = { 1.0f, 1.0f };
v_f32_2 XCP_CAL(ADC_Gain);
v_f32_2 XCP_CAL(ADC_Offset_V);
/* high level of the PWM outputs */
v_f32 ADC_Vio_V = 3.3f;
v_f32 XCP_CAL(ADC_Vio_V);
/* RC filters: 47 kohm, 220 nF */
v_f32 ADC_Tau_ms = 10.34f;
v_f32 XCP_CAL(ADC_Tau_ms);
/* PWM frequency of the ADC tests */
v_f32 ADC_TestCarrier_Hz = 10000.0f;
v_f32 XCP_CAL(ADC_TestCarrier_Hz);

v_u32 CTU_Delay_ns = 2000U;
v_u32 XCP_CAL(CTU_Delay_ns);

v_u8 CAN0_WaveEnable = 1U;
v_u8 XCP_CAL(CAN0_WaveEnable);

v_u8 XCP_CAL(CAN1_WaveEnable);

v_u8 CAN0_StatusEnable = 1U;
v_u8 XCP_CAL(CAN0_StatusEnable);

v_u8 XCP_CAL(CAN1_StatusEnable);

v_u32 CAN0_BitRate_kbps = 500U;
v_u32 XCP_CAL(CAN0_BitRate_kbps);

v_u32 CAN1_BitRate_kbps = 500U;
v_u32 XCP_CAL(CAN1_BitRate_kbps);

/* of the bit rate, for XCP DAQ */
v_u32 CAN0_DaqBudget_pct = 60U;
v_u32 XCP_CAL(CAN0_DaqBudget_pct);

v_u32_2 UART_Baud = { 115200U, 115200U };
v_u32_2 XCP_CAL(UART_Baud);
v_u32 UART_Period_ms = 100U;
v_u32 XCP_CAL(UART_Period_ms);
v_u32 UART_Timeout_ms = 50U;
v_u32 XCP_CAL(UART_Timeout_ms);
/* 0 none, 1 even, 2 odd */
v_u8_2 XCP_CAL(UART_Parity);
v_u8_2 UART_StopBits = { 1U, 1U };
v_u8_2 XCP_CAL(UART_StopBits);
v_u8 UART_LoopEnable = 1U;
v_u8 XCP_CAL(UART_LoopEnable);
v_u8 UART_PacketSize = 32U;
v_u8 XCP_CAL(UART_PacketSize);
/* 0 0x55, 1 0xAA, 2 walking 1, 3 walking 0, 4 pseudorandom */
v_u8 UART_Pattern = 4U;
v_u8 XCP_CAL(UART_Pattern);

v_u8 Wave_Sine_Enable = 1U;
v_u8 XCP_CAL(Wave_Sine_Enable);
v_u8 Wave_Square_Enable = 1U;
v_u8 XCP_CAL(Wave_Square_Enable);
v_u8 Wave_Saw_Enable = 1U;
v_u8 XCP_CAL(Wave_Saw_Enable);
v_u8 XCP_CAL(Wave_Saw_Reverse);
v_f32 Wave_Sine_Frequency_Hz = 1.0f;
v_f32 XCP_CAL(Wave_Sine_Frequency_Hz);
v_f32 Wave_Sine_Amplitude = 1.0f;
v_f32 XCP_CAL(Wave_Sine_Amplitude);
v_f32 XCP_CAL(Wave_Sine_Offset);
v_f32 XCP_CAL(Wave_Sine_Phase_deg);
v_f32 Wave_Square_Frequency_Hz = 1.0f;
v_f32 XCP_CAL(Wave_Square_Frequency_Hz);
v_f32 Wave_Square_Amplitude = 1.0f;
v_f32 XCP_CAL(Wave_Square_Amplitude);
v_f32 XCP_CAL(Wave_Square_Offset);
v_f32 Wave_Square_Duty_pct = 50.0f;
v_f32 XCP_CAL(Wave_Square_Duty_pct);
v_f32 XCP_CAL(Wave_Square_Phase_deg);
v_f32 Wave_Saw_Frequency_Hz = 1.0f;
v_f32 XCP_CAL(Wave_Saw_Frequency_Hz);
v_f32 Wave_Saw_Amplitude = 1.0f;
v_f32 XCP_CAL(Wave_Saw_Amplitude);
v_f32 XCP_CAL(Wave_Saw_Offset);
v_f32 XCP_CAL(Wave_Saw_Phase_deg);

v_u8 LED_RGB_Enable = 1U;
v_u8 XCP_CAL(LED_RGB_Enable);
v_u8 LED_Red_Enable = 1U;
v_u8 XCP_CAL(LED_Red_Enable);
v_u8 LED_Green_Enable = 1U;
v_u8 XCP_CAL(LED_Green_Enable);
v_u8 LED_Blue_Enable = 1U;
v_u8 XCP_CAL(LED_Blue_Enable);
/* 0 manual, 1 failure, 2 passing, 3 communication, 4 CAN0, 5 CAN1, 6 XCP,
 * 7 UART, 8 heartbeat, 9 sine, 10 square, 11 sawtooth, 12 potentiometer */
v_u8 LED_Red_Source = 1U;
v_u8 XCP_CAL(LED_Red_Source);
v_u8 LED_Green_Source = 2U;
v_u8 XCP_CAL(LED_Green_Source);
v_u8 LED_Blue_Source = 3U;
v_u8 XCP_CAL(LED_Blue_Source);
v_u8 XCP_CAL(LED_Red_Manual);
v_u8 XCP_CAL(LED_Green_Manual);
v_u8 XCP_CAL(LED_Blue_Manual);
v_u8 LED_Blink5_Enable = 1U;
v_u8 XCP_CAL(LED_Blink5_Enable);
/* PA5, PA6, PA7: LED2 to LED4 of Blink5 */
v_u32_3 LED_Blink5_Period_ms = { 500U, 250U, 125U };
v_u32_3 XCP_CAL(LED_Blink5_Period_ms);

v_u32 SENT_Tick_us = 50U;
v_u32 XCP_CAL(SENT_Tick_us);
v_u32_3 SENT_Data = { 0x123456U, 0xABCDEFU, 0x0F5A3CU };
v_u32_3 XCP_CAL(SENT_Data);

v_u32 PIT_TestPeriod_us = 500U;
v_u32 XCP_CAL(PIT_TestPeriod_us);

v_u8_3 FAULT_ActiveHigh = { 1U, 1U, 1U };
v_u8_3 XCP_CAL(FAULT_ActiveHigh);
v_u8 XCP_CAL(FAULT_Filter);
/* fault input to outputs off, as the eTimer pins see it */
v_u32 FAULT_ResponseLimit_us = 10U;
v_u32 XCP_CAL(FAULT_ResponseLimit_us);

v_u8 RTOS_FastEnable = 1U;
v_u8 XCP_CAL(RTOS_FastEnable);
v_u8 RTOS_SlowEnable = 1U;
v_u8 XCP_CAL(RTOS_SlowEnable);
v_u32 RTOS_MatrixRepeat = 4U;
v_u32 XCP_CAL(RTOS_MatrixRepeat);
v_f32 RTOS_LpfCutoff_Hz = 5.0f;
v_f32 XCP_CAL(RTOS_LpfCutoff_Hz);
v_f32 RTOS_PidKp = 1.0f;
v_f32 XCP_CAL(RTOS_PidKp);
v_f32 RTOS_PidKi = 2.0f;
v_f32 XCP_CAL(RTOS_PidKi);
v_f32 XCP_CAL(RTOS_PidKd);

/* ---- measurements ---- */

/* 0 disarmed, 1 armed, 2 running, 3 passed, 4 failed */
v_u8 XCP_MEAS(HIL_State, "DAQ_10ms");
v_u8 XCP_MEAS(HIL_Armed, "DAQ_Fast");
v_u8 XCP_MEAS(HIL_GroundSense, "DAQ_100ms");
v_u8 XCP_MEAS(HIL_HarnessPresent, "DAQ_100ms");
v_u8 XCP_MEAS(HIL_CurrentTest, "DAQ_10ms");
v_f32 XCP_MEAS(HIL_GroundVoltage_V, "DAQ_100ms");
v_u32 XCP_MEAS(HIL_TestPassedCount, "DAQ_100ms");
v_u32 XCP_MEAS(HIL_TestFailedCount, "DAQ_100ms");
/* bit n: test n failed */
v_u32 XCP_MEAS(HIL_TestStatusMask, "DAQ_100ms");
/* bit n: test n ran */
v_u32 XCP_MEAS(HIL_TestDoneMask, "DAQ_100ms");
v_u32 XCP_MEAS(HIL_RunCount, "DAQ_100ms");
v_u32 XCP_MEAS(HIL_DisarmLatency_us, "DAQ_100ms");
v_u32 XCP_MEAS(HIL_CommRejected, "DAQ_100ms");
/* 0 not run, 1 pass, 2 fail, 3 skipped */
v_u8_32 XCP_MEAS(HIL_TestResult, "DAQ_100ms");
/* what decided the test, see requirements/STD.md */
v_f32_32 XCP_MEAS(HIL_TestValue, "DAQ_100ms");

v_f32_6 XCP_MEAS(PWM_CommandedFrequency_Hz, "DAQ_Fast");
v_f32_6 XCP_MEAS(PWM_CommandedDuty_pct, "DAQ_Fast");
v_f32_6 XCP_MEAS(PWM_FrequencyError_Hz, "DAQ_Fast");
v_f32_6 XCP_MEAS(PWM_DutyError_pct, "DAQ_Fast");
v_u32_3 XCP_MEAS(PWM_FaultCount, "DAQ_100ms");
v_u32_3 XCP_MEAS(PWM_FaultLatency_ns, "DAQ_100ms");

v_f32_6 XCP_MEAS(ETIMER_MeasuredFrequency_Hz, "DAQ_Fast");
v_f32_6 XCP_MEAS(ETIMER_MeasuredDuty_pct, "DAQ_Fast");
v_u32_6 XCP_MEAS(ETIMER_HighTime_ns, "DAQ_10ms");
v_u32_6 XCP_MEAS(ETIMER_LowTime_ns, "DAQ_10ms");
v_u32_6 XCP_MEAS(ETIMER_Latency_ns, "DAQ_10ms");
v_u32_6 XCP_MEAS(ETIMER_OverrunCount, "DAQ_100ms");
v_u32_6 XCP_MEAS(ETIMER_MissingCount, "DAQ_100ms");
v_u8_6 XCP_MEAS(ETIMER_Valid, "DAQ_Fast");
v_u64_6 XCP_MEAS(ETIMER_EdgeCount, "DAQ_100ms");

v_u16_3 XCP_MEAS(ADC0_Raw, "DAQ_Fast");

v_u16_3 XCP_MEAS(ADC1_Raw, "DAQ_Fast");

v_f32_3 XCP_MEAS(ADC0_Voltage_V, "DAQ_Fast");

v_f32_3 XCP_MEAS(ADC1_Voltage_V, "DAQ_Fast");

v_f32_3 XCP_MEAS(ADC_ExpectedVoltage_V, "DAQ_Fast");
v_f32_3 XCP_MEAS(ADC_VoltageError_V, "DAQ_Fast");
v_f32_3 XCP_MEAS(ADC_Average_V, "DAQ_10ms");
v_f32_3 XCP_MEAS(ADC_Min_V, "DAQ_100ms");
v_f32_3 XCP_MEAS(ADC_Max_V, "DAQ_100ms");
v_f32_3 XCP_MEAS(ADC_StdDev_V, "DAQ_100ms");
v_f32 XCP_MEAS(ADC_Potentiometer_V, "DAQ_10ms");
v_f32 XCP_MEAS(ADC_TauMeasured_ms, "DAQ_100ms");
v_u32_2 XCP_MEAS(ADC_ConversionTime_ns, "DAQ_100ms");

v_u32 XCP_MEAS(CTU_TriggerCount, "DAQ_100ms");
v_u32 XCP_MEAS(CTU_ResultCount, "DAQ_100ms");
v_u32 XCP_MEAS(CTU_ErrorCount, "DAQ_100ms");

v_u32 XCP_MEAS(GPIO_CommandedMask, "DAQ_Fast");
v_u32 XCP_MEAS(GPIO_MeasuredMask, "DAQ_Fast");
v_u32 XCP_MEAS(GPIO_Mismatches, "DAQ_10ms");
v_u64_3 XCP_MEAS(GPIO_InterruptCount, "DAQ_10ms");
v_u32_3 XCP_MEAS(GPIO_InterruptLatency_ns, "DAQ_10ms");
v_u32_3 XCP_MEAS(GPIO_EdgeTime_us, "DAQ_10ms");
v_u32 XCP_MEAS(GPIO_MissedEdges, "DAQ_10ms");
v_u32 XCP_MEAS(GPIO_ExtraEdges, "DAQ_10ms");

v_f32 XCP_MEAS(Wave_Sine_Value, "DAQ_Fast");
v_f32 XCP_MEAS(Wave_Square_Value, "DAQ_Fast");
v_f32 XCP_MEAS(Wave_Saw_Value, "DAQ_Fast");
v_u16 XCP_MEAS(Wave_Time_ms, "DAQ_Fast");
v_u16 XCP_MEAS(Wave_Sequence, "DAQ_Fast");

v_u64 XCP_MEAS(CAN0_TxCount, "DAQ_100ms");
v_u64 XCP_MEAS(CAN0_RxCount, "DAQ_100ms");

v_u64 XCP_MEAS(CAN1_TxCount, "DAQ_100ms");
v_u64 XCP_MEAS(CAN1_RxCount, "DAQ_100ms");

v_u32_2 XCP_MEAS(CAN_BusOffCount, "DAQ_100ms");
v_u32_2 XCP_MEAS(CAN_ErrorCount, "DAQ_100ms");
v_u32_2 XCP_MEAS(CAN_DroppedCount, "DAQ_100ms");
v_u32_2 XCP_MEAS(CAN_LostCount, "DAQ_100ms");

v_u32_2 XCP_MEAS(UART_PacketCount, "DAQ_100ms");
v_u32_2 XCP_MEAS(UART_CRCErrorCount, "DAQ_100ms");
v_u32_2 XCP_MEAS(UART_LoopbackLatency_us, "DAQ_100ms");
v_u32 XCP_MEAS(UART_TimeoutCount, "DAQ_100ms");
v_u32_2 XCP_MEAS(UART_OverflowCount, "DAQ_100ms");

v_u32_3 XCP_MEAS(SENT_ValidFrameCount, "DAQ_100ms");
v_u32_3 XCP_MEAS(SENT_CRCErrorCount, "DAQ_100ms");
v_u32_3 XCP_MEAS(SENT_LastData, "DAQ_100ms");

v_u32 XCP_MEAS(PIT_MinPeriod_ns, "DAQ_100ms");
v_u32 XCP_MEAS(PIT_MaxPeriod_ns, "DAQ_100ms");

v_u8 XCP_MEAS(LED_RGB_ActualMask, "DAQ_10ms");

v_u8 XCP_MEAS(Heartbeat, "DAQ_100ms");

v_f32 XCP_MEAS(RTOS_CPU_Load_pct, "DAQ_1s");
v_u32 XCP_MEAS(RTOS_OverrunCount, "DAQ_1s");
v_u32 XCP_MEAS(RTOS_TickIrqRate_Hz, "DAQ_1s");
v_u32 XCP_MEAS(RTOS_TicksSuppressed, "DAQ_1s");
v_u32 XCP_MEAS(SYS_CoreClock_Hz, "DAQ_1s");
/* in the order of the task table in main.c */
v_u32_12 XCP_MEAS(RTOS_StackFree_pct, "DAQ_1s");

v_f32 XCP_MEAS(MODEL_Lpf_V, "DAQ_Fast");
v_f32 XCP_MEAS(MODEL_Butterworth_V, "DAQ_10ms");
v_f32 XCP_MEAS(MODEL_Pid, "DAQ_10ms");
v_f32 XCP_MEAS(MODEL_Observer_V, "DAQ_10ms");
v_f32 XCP_MEAS(MODEL_Rms, "DAQ_100ms");
v_f32 XCP_MEAS(MODEL_SpectrumPeak_Hz, "DAQ_100ms");
v_f32 XCP_MEAS(MODEL_SpectrumAmplitude_V, "DAQ_100ms");
v_f32 XCP_MEAS(MODEL_MatrixTrace, "DAQ_100ms");

float cal_f(float v, float lo, float hi)
{
    if (!(v >= lo)) {
        return lo;
    }
    return (v > hi) ? hi : v;
}

uint32_t cal_u(uint32_t v, uint32_t lo, uint32_t hi)
{
    if (v < lo) {
        return lo;
    }
    return (v > hi) ? hi : v;
}
