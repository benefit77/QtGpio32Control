#ifndef __libgpiopwn_h
#define __libgpiopwn_h

/* ============================================================
 * 旧版 API 固件的 libgpiopwn 接口
 *
 * 参考: C:\Users\Administrator\Desktop\TL\16-32路GPIO\旧
 *       - GPIO_函数调用说明.docx
 *       - PWN\GPIO_PWN(源码）\projects\libgpiopwn
 *
 * 与新版 SDK 头文件（16-32路GPIO\windows\库文件\include\libgpiopwn.h）
 * 的差别，也就是本项目“适配旧版 API 固件”的关键点:
 *   1. GetFirmwareVersion() 返回 uint8_t，旧版固件正常返回 0x6E
 *   2. 没有 libgpiopwn_GPIO_SetAllOutputChannelsLevel()，
 *      批量设置输出电平只能逐通道调用 SetOutputChannelLevel()
 *   3. PWM 只有 1..4 通道，占空比范围 0..100
 *   4. ADC 只有 1..6 通道
 *   5. DAC 只有 1..2 通道，输出电压权重范围 0..4095
 * ============================================================ */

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
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint8_t libgpiopwn_GetFirmwareVersion ();  								//获取固件版本，旧版固件正常为 0x6E

libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint16_t libgpiopwn_GPIO_GetAllInputChannelsLevel ();		    			//获取所有输入通道的电平
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint16_t libgpiopwn_GPIO_GetAllOutputChannelsLevel (); 					//获取所有输出通道的电平
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_GPIO_SetOutputChannelLevel (uint8_t arg_channel_order, bool arg_level);  //设置输出通道的电平，第一个参数是从1到16选择通道，第二个参数是电平，true代表高电平，false代表低电平

libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint8_t libgpiopwn_PWN_GetAllChannelsEndis ();					//获取所有PWM通道是否已结束
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_PWN_EndisChannel (uint8_t arg_channel_order, bool arg_tof);	//结束PWM通道，第一个参数是从1到4选择通道，第二个参数是是否结束，true代表结束，false代表不结束
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint32_t libgpiopwn_PWN_GetChannelFrequency (uint8_t arg_channel_order);	//获取PWM通道的频率
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_PWN_SetChannelFrequency (uint8_t arg_channel_order, uint32_t arg_channel_frequency);//设置PWM通道的频率，第一个参数是从1到4选择通道，第二个参数是频率，单位是Hz
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint8_t libgpiopwn_PWN_GetChannelDutyRatio (uint8_t arg_channel_order);	//获取PWM通道的占空比
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_PWN_SetChannelDutyRatio (uint8_t arg_channel_order, uint8_t arg_duty_ratio);//设置PWM通道的占空比，第一个参数是从1到4选择通道，第二个参数是占空比，范围是0到100
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint16_t libgpiopwn_PWN_GetChannelOntimeSteps (uint8_t arg_channel_order);	//获取PWM通道的占空比步长
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_PWN_SetChannelOntimeSteps (uint8_t arg_channel_order, uint16_t arg_ontime_steps);//设置PWM通道的占空比步长，第一个参数是从1到4选择通道，第二个参数是占空比步长，单位是步长

libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API float libgpiopwn_ADC_GetChannelVoltage (uint8_t arg_channel_order);	//获取ADC通道的电压，单位是V，第一个参数是从1到6选择通道

libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint8_t libgpiopwn_DAC_GetAllChannelsEndis ();					//获取所有DAC通道是否已结束
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_DAC_EndisChannel (uint8_t arg_channel_order, bool arg_tof);	//结束DAC通道，第一个参数是从1到2选择通道，第二个参数是是否结束，true代表结束，false代表不结束
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API uint16_t libgpiopwn_DAC_GetChannelOutputVoltageWeight (uint8_t arg_channel_order);	//获取DAC通道的输出电压权重，第一个参数是从1到2选择通道
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void libgpiopwn_DAC_SetChannelOutputVoltageWeight (uint8_t arg_channel_order, uint16_t arg_outvolt_weight);//设置DAC通道的输出电压权重，第一个参数是从1到2选择通道，第二个参数是输出电压权重，范围是0到4095

typedef void (*libgpiopwn_Dbglog_Callback)(const char* arg_cstr);//调试日回调函数，参数是调试日字符串
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void __libgpiopwn_MountunDbglogCallback (bool arg_tof, libgpiopwn_Dbglog_Callback arg_cb);//挂载调试日回调函数，参数是是否挂载，第二个参数是回调函数指针
libgpiopwn_EXTERN_C libgpiopwn_EXPORT_API void __libgpiopwn_EndisDbglog (bool arg_tof);//结束调试日回调函数，参数是是否结束

#endif // __libgpiopwn_h
