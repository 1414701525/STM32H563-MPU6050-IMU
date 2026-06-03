/**
 * @file biasMemory.h
 * @brief 零偏存储模块头文件
 * @details 该模块提供零偏数据的跨会话持久化存储接口。
 *
 * 设计说明：
 * - V1版本仅使用RAM缓存，数据在断电后丢失
 * - API设计为后端无关，便于后续扩展Flash/NVM持久化
 * - main.c可通过统一的Load/Save接口操作零偏数据
 *
 * 使用流程：
 * 1. 系统启动时调用BiasMemory_Init()初始化
 * 2. 通过BiasMemory_Load()加载上次保存的零偏
 * 3. 运行过程中通过BiasMemory_Save()保存新的零偏快照
 * 4. 可通过BiasMemory_IsValid()检查缓存有效性
 */

#ifndef __BIAS_MEMORY_H__
#define __BIAS_MEMORY_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

    /**
     * @brief 零偏存储结构体
     * @details 存储一个零偏快照及其元数据
     */
    typedef struct
    {
        float bias_x;           /* X轴零偏值，单位deg/s */
        float bias_y;           /* Y轴零偏值，单位deg/s */
        float temperature_degC; /* 保存时的温度，单位摄氏度(预留用于温度补偿) */
        uint32_t timestamp_ms;  /* 保存时的时间戳，单位ms(预留用于老化检测) */
        float confidence;       /* 保存时的静止置信度，范围[0,1] */
        uint8_t valid;          /* 有效标志：1表示数据有效，0表示无效 */
    } BiasMemory_t;

    /*============================================================================*/
    /*                        函数声明                                             */
    /*============================================================================*/

    /**
     * @brief 初始化零偏存储模块
     * @details V1版本仅使用RAM，不在此处清零缓存，
     *          以保证同一次运行中的重新初始化不会丢失已保存的零偏
     */
    void BiasMemory_Init(void);

    /**
     * @brief 检查RAM缓存是否包含有效的零偏快照
     * @retval 1 有效，0 无效
     */
    uint8_t BiasMemory_IsValid(void);

    /**
     * @brief 将当前RAM快照复制到输出结构体
     * @param out_memory 输出结构体指针
     * @retval 0 成功，-1 参数错误
     */
    int8_t BiasMemory_Load(BiasMemory_t *out_memory);

    /**
     * @brief 将完整快照保存到RAM缓存
     * @param memory 要保存的零偏快照指针
     * @retval 0 成功，-1 参数错误或数据无效
     * @note 只有valid字段为1的快照才会被保存
     */
    int8_t BiasMemory_Save(const BiasMemory_t *memory);

    /**
     * @brief 显式使缓存无效化
     * @details 预留给未来的会话管理/NVM同步使用
     */
    void BiasMemory_Invalidate(void);

#ifdef __cplusplus
}
#endif

#endif /* __BIAS_MEMORY_H__ */
