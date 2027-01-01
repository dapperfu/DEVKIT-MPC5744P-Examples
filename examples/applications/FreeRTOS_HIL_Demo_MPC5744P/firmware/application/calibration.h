/*
 * calibration.h - everything an XCP master can change (calibrations) and read
 * (measurements). calibration.c has the defaults and the A2L annotations.
 *
 * Calibrations are in RAM: a reset restores the defaults. A task takes a
 * value through cal_f() or cal_u(), which keep it in range, so a master
 * cannot make a driver do something it does not support.
 */
#ifndef CALIBRATION_H
#define CALIBRATION_H

#include <stdint.h>

typedef volatile uint8_t  v_u8;
typedef volatile uint16_t v_u16;
typedef volatile uint32_t v_u32;
typedef volatile uint64_t v_u64;
typedef volatile float    v_f32;

/* ---- calibrations ---- */
extern v_u8  HIL_Enable, HIL_AutoStart, HIL_Command, HIL_GroundSenseRequired;
extern v_u32 HIL_TestSelect, HIL_SettleTime_ms;
extern v_f32 HIL_FreqTolerance_pct, HIL_DutyTolerance_pct;
extern v_f32 HIL_AdcTolerance_V, HIL_AdcMatchTolerance_V;

extern v_u8  Blink6_Enable, Blink6_Mode;
extern v_u8  Blink6_ChannelEnable[6], Blink6_Polarity[6], Blink6_WaveformSource[6];
extern v_u32 Blink6_Frequency_Hz[3], Blink6_Deadtime_ns[3];
extern v_f32 Blink6_Duty_pct[6], Blink6_Phase_deg[6], Blink6_BlinkFrequency_Hz[6];

extern v_u8  GPIO_Polarity[3];
extern v_u32 GPIO_Settle_ms;
extern v_u8  ETIMER_FilterPeriod, ETIMER_FilterCount;
extern v_u32 ETIMER_Timeout_ms;

extern v_u8  ADC_SampleClocks;
extern v_f32 ADC_Vref_V[2], ADC_Gain[2], ADC_Offset_V[2], ADC_Vio_V, ADC_Tau_ms;
extern v_f32 ADC_TestCarrier_Hz;
extern v_u32 CTU_Delay_ns;

extern v_u8  CAN0_WaveEnable, CAN1_WaveEnable, CAN0_StatusEnable, CAN1_StatusEnable;
extern v_u32 CAN0_BitRate_kbps, CAN1_BitRate_kbps, CAN0_DaqBudget_pct;
extern v_u32 UART_Baud[2], UART_Period_ms, UART_Timeout_ms;
extern v_u8  UART_Parity[2], UART_StopBits[2], UART_LoopEnable, UART_PacketSize, UART_Pattern;

extern v_u8  Wave_Sine_Enable, Wave_Square_Enable, Wave_Saw_Enable, Wave_Saw_Reverse;
extern v_f32 Wave_Sine_Frequency_Hz, Wave_Sine_Amplitude, Wave_Sine_Offset, Wave_Sine_Phase_deg;
extern v_f32 Wave_Square_Frequency_Hz, Wave_Square_Amplitude, Wave_Square_Offset;
extern v_f32 Wave_Square_Duty_pct, Wave_Square_Phase_deg;
extern v_f32 Wave_Saw_Frequency_Hz, Wave_Saw_Amplitude, Wave_Saw_Offset, Wave_Saw_Phase_deg;

extern v_u8  LED_RGB_Enable, LED_Red_Enable, LED_Green_Enable, LED_Blue_Enable;
extern v_u8  LED_Red_Source, LED_Green_Source, LED_Blue_Source;
extern v_u8  LED_Red_Manual, LED_Green_Manual, LED_Blue_Manual, LED_Blink5_Enable;
extern v_u32 LED_Blink5_Period_ms[3];

extern v_u32 SENT_Tick_us, SENT_Data[3];
extern v_u32 PIT_TestPeriod_us;
extern v_u8  FAULT_ActiveHigh[3], FAULT_Filter;
extern v_u32 FAULT_ResponseLimit_us;
extern v_u8  RTOS_FastEnable, RTOS_SlowEnable;
extern v_u32 RTOS_MatrixRepeat;
extern v_f32 RTOS_LpfCutoff_Hz, RTOS_PidKp, RTOS_PidKi, RTOS_PidKd;

/* ---- measurements ---- */
extern v_u8  HIL_State, HIL_Armed, HIL_GroundSense, HIL_HarnessPresent, HIL_CurrentTest;
extern v_f32 HIL_GroundVoltage_V;
extern v_u32 HIL_TestPassedCount, HIL_TestFailedCount, HIL_TestStatusMask, HIL_TestDoneMask;
extern v_u32 HIL_RunCount, HIL_DisarmLatency_us, HIL_CommRejected;
extern v_u8  HIL_TestResult[32];
extern v_f32 HIL_TestValue[32];

extern v_f32 PWM_CommandedFrequency_Hz[6], PWM_CommandedDuty_pct[6];
extern v_f32 PWM_FrequencyError_Hz[6], PWM_DutyError_pct[6];
extern v_u32 PWM_FaultCount[3], PWM_FaultLatency_ns[3];
extern v_f32 ETIMER_MeasuredFrequency_Hz[6], ETIMER_MeasuredDuty_pct[6];
extern v_u32 ETIMER_HighTime_ns[6], ETIMER_LowTime_ns[6], ETIMER_Latency_ns[6];
extern v_u32 ETIMER_OverrunCount[6], ETIMER_MissingCount[6];
extern v_u8  ETIMER_Valid[6];
extern v_u64 ETIMER_EdgeCount[6];

extern v_u16 ADC0_Raw[3], ADC1_Raw[3];
extern v_f32 ADC0_Voltage_V[3], ADC1_Voltage_V[3], ADC_ExpectedVoltage_V[3], ADC_VoltageError_V[3];
extern v_f32 ADC_Average_V[3], ADC_Min_V[3], ADC_Max_V[3], ADC_StdDev_V[3];
extern v_f32 ADC_Potentiometer_V, ADC_TauMeasured_ms;
extern v_u32 ADC_ConversionTime_ns[2];
extern v_u32 CTU_TriggerCount, CTU_ResultCount, CTU_ErrorCount;

extern v_u32 GPIO_CommandedMask, GPIO_MeasuredMask, GPIO_Mismatches;
extern v_u64 GPIO_InterruptCount[3];
extern v_u32 GPIO_InterruptLatency_ns[3], GPIO_EdgeTime_us[3], GPIO_MissedEdges, GPIO_ExtraEdges;

extern v_f32 Wave_Sine_Value, Wave_Square_Value, Wave_Saw_Value;
extern v_u16 Wave_Time_ms, Wave_Sequence;

extern v_u64 CAN0_TxCount, CAN0_RxCount, CAN1_TxCount, CAN1_RxCount;
extern v_u32 CAN_BusOffCount[2], CAN_ErrorCount[2], CAN_DroppedCount[2], CAN_LostCount[2];
extern v_u32 UART_PacketCount[2], UART_CRCErrorCount[2], UART_LoopbackLatency_us[2];
extern v_u32 UART_TimeoutCount, UART_OverflowCount[2];
extern v_u32 SENT_ValidFrameCount[3], SENT_CRCErrorCount[3], SENT_LastData[3];
extern v_u32 PIT_MinPeriod_ns, PIT_MaxPeriod_ns;

extern v_u8  LED_RGB_ActualMask, Heartbeat;
extern v_f32 RTOS_CPU_Load_pct;
extern v_u32 RTOS_OverrunCount, RTOS_TickIrqRate_Hz, RTOS_TicksSuppressed, SYS_CoreClock_Hz, RTOS_StackFree_pct[12];
extern v_f32 MODEL_Lpf_V, MODEL_Butterworth_V, MODEL_Pid, MODEL_Observer_V;
extern v_f32 MODEL_Rms, MODEL_SpectrumPeak_Hz, MODEL_SpectrumAmplitude_V, MODEL_MatrixTrace;

float cal_f(float v, float lo, float hi);           /* NaN gives lo */
uint32_t cal_u(uint32_t v, uint32_t lo, uint32_t hi);

#endif
