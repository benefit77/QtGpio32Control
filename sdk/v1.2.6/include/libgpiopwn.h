#ifndef __libgpiopwn_h
#define __libgpiopwn_h

//#define LIB_BC_debug
//#define LIB_BC_build_as_dll
//#define LIB_BC_use_as_dll

#ifdef __cplusplus
	#include <cstdint>
	#define libgpiopwn_EXTERN_C extern "C"
#else
	#include <stdbool.h>
	#include <stdint.h>
	#define libgpiopwn_EXTERN_C extern
#endif
#ifdef LIB_BC_build_as_dll
	#define libgpiopwn_EXPORT_API __declspec(dllexport)
#elif defined(LIB_BC_use_as_dll)
	#define libgpiopwn_EXPORT_API __declspec(dllimport)
#else
	#define libgpiopwn_EXPORT_API
#endif

libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API bool libgpiopwn_Init ();				//初始化libgpiopwn，返回的bool代表是否成功
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_Deinit ();			//卸载libgpiopwn

libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_SetTransferTimeout(uint32_t arg_timeout_ms); 				//设置与硬件通信的超时
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint32_t libgpiopwn_GetFirmwareVersion ();  								//获取固件版本(0x00MMNNPP, PP=patch, NN=minor, MM=major)
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_Ping ();										//心跳检测（Ping）

libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint16_t libgpiopwn_GPIO_GetAllInputChannelsLevel ();		    			//获取所有输入通道的电平
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint16_t libgpiopwn_GPIO_GetAllOutputChannelsLevel (); 					//获取所有输出通道的电平
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_GPIO_SetOutputChannelLevel (uint8_t arg_channel_order, bool arg_level);  //设置输出通道的电平，第一个参数是从1到16选择通道，第二个参数是电平，true代表高电平，false代表低电平
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_GPIO_SetAllOutputChannelsLevel (uint16_t arg_channel_bitfield, bool arg_level);//设置所有输出通道的电平，第一个参数是通道的位字段，第二个参数是电平，true代表高电平，false代表低电平

libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint8_t libgpiopwn_PWN_GetAllChannelsEndis ();					//获取所有PWM通道的使能状态
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_PWN_EndisChannel (uint8_t arg_channel_order, bool arg_tof);	//使能/禁用PWM通道，第一个参数是从1到4选择通道，第二个参数是是否使能，true代表使能，false代表禁用
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint32_t libgpiopwn_PWN_GetChannelFrequency (uint8_t arg_channel_order);	//获取PWM通道的频率
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_PWN_SetChannelFrequency (uint8_t arg_channel_order, uint32_t arg_channel_frequency);//设置PWM通道的频率，第一个参数是从1到4选择通道，第二个参数是频率，单位是Hz
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint8_t libgpiopwn_PWN_GetChannelDutyRatio (uint8_t arg_channel_order);	//获取PWM通道的占空比
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_PWN_SetChannelDutyRatio (uint8_t arg_channel_order, uint8_t arg_duty_ratio);//设置PWM通道的占空比，第一个参数是从1到4选择通道，第二个参数是占空比百分比，范围是0到100
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint16_t libgpiopwn_PWN_GetChannelOntimeSteps (uint8_t arg_channel_order);	//获取PWM通道的占空比步长
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_PWN_SetChannelOntimeSteps (uint8_t arg_channel_order, uint16_t arg_ontime_steps);//设置PWM通道的占空比步长，第一个参数是从1到4选择通道，第二个参数是占空比步长，单位是步长
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API bool libgpiopwn_PWM_StartFixedPulse (uint8_t arg_channel_order, uint32_t arg_pulse_count);	//启动PWM固定脉冲输出
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint32_t libgpiopwn_PWM_GetSentPulseCount (uint8_t arg_channel_order);			//获取已发送脉冲数
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API bool libgpiopwn_PWM_IsFixedPulseComplete (uint8_t arg_channel_order);			//检查固定脉冲是否发送完成
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API bool libgpiopwn_PWM_StopFixedPulse (uint8_t arg_channel_order);				//停止固定脉冲输出

libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API float libgpiopwn_ADC_GetChannelVoltage (uint8_t arg_channel_order);	//获取ADC通道的电压，单位是V

libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint8_t libgpiopwn_DAC_GetAllChannelsEndis ();					//获取所有DAC通道的使能状态
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_DAC_EndisChannel (uint8_t arg_channel_order, bool arg_tof);	//使能/禁用DAC通道，第一个参数是从1到2选择通道，第二个参数是是否使能，true代表使能，false代表禁用
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint16_t libgpiopwn_DAC_GetChannelOutputVoltageWeight (uint8_t arg_channel_order);	//获取DAC通道的输出电压权重
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_DAC_SetChannelOutputVoltageWeight (uint8_t arg_channel_order, uint16_t arg_outvolt_weight);//设置DAC通道的输出电压权重，第一个参数是从1到2选择通道，第二个参数是输出电压权重，范围是0到4095

libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint8_t libgpiopwn_PTO_GetAllChannelsStartop ();						//获取所有PTO通道的启停状态，返回值是位字段
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API bool libgpiopwn_PTO_Startop (uint8_t arg_channel_order, bool arg_tof, uint32_t arg_pulse_count);	//启停PTO通道，第一个参数是从1到4选择通道，第二个参数是是否启动，true启动false停止，第三个参数是脉冲数量
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint32_t libgpiopwn_PTO_GetChannelFrequency (uint8_t arg_channel_order);	//获取PTO通道的频率
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API bool libgpiopwn_PTO_SetChannelFrequency (uint8_t arg_channel_order, uint32_t arg_channel_frequency);//设置PTO通道的频率


libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API bool libgpiopwn_DI_FreqCounterStart ();								//启动DI频率计数
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API bool libgpiopwn_DI_FreqCounterReadSummary (uint32_t* arg_out_total_count, uint32_t* arg_out_elapsed_ms);//读取DI计数汇总
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint32_t libgpiopwn_DI_FreqCounterReadChannel (uint8_t arg_channel_index);//按通道读取DI计数值，channel_index从0到15

typedef void (*libgpiopwn_Dbglog_Callback)(const char* arg_cstr);//调试日志回调函数，参数是调试日志字符串
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void __libgpiopwn_MountunDbglogCallback (bool arg_tof, libgpiopwn_Dbglog_Callback arg_cb);//挂载/卸载调试日志回调函数，第一个参数是是否挂载，第二个参数是回调函数指针
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void __libgpiopwn_EndisDbglog (bool arg_tof);//使能/禁用调试日志输出，参数是是否使能，true代表使能，false代表禁用

#endif // __libgpiopwn_h