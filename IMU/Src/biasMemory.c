/**
 * @file biasMemory.c
 * @brief 零偏存储模块实现
 * @details 该模块实现零偏数据的RAM缓存存储，用于跨会话复用固定零偏。
 *
 * V1版本特性：
 * - 仅使用RAM缓存，数据在断电后丢失
 * - API设计为后端无关，便于后续扩展Flash/NVM持久化
 * - main.c可通过统一的Load/Save接口操作零偏数据，无需关心存储细节
 *
 * 使用场景：
 * - 系统运行过程中检测到稳定的零偏时保存
 * - 系统重新初始化时加载上次保存的零偏作为初始值
 */

#include "biasMemory.h"

#include <stddef.h>
#include <string.h>

/*============================================================================*/
/*                        私有变量定义                                         */
/*============================================================================*/

/**
 * @brief 全局零偏缓存
 * @details 静态变量，在程序运行期间保持有效
 *          同一次上电运行中的多次初始化不会丢失已保存的数据
 */
static BiasMemory_t g_bias_memory_cache = {0};

/*============================================================================*/
/*                        函数实现                                             */
/*============================================================================*/

/**
 * @brief 初始化零偏存储模块
 * @details V1版本仅使用RAM，不在此处清零缓存，
 *          以保证同一次运行中的重新初始化不会丢失已保存的零偏
 */
void BiasMemory_Init(void)
{
    /*
     * V1 keeps data in RAM only.
     * Do not clear the cache here, otherwise the next scene re-init in the same
     * runtime would lose the saved bias.
     */
}

/**
 * @brief 检查RAM缓存是否包含有效的零偏快照
 * @retval 1 有效，0 无效
 */
uint8_t BiasMemory_IsValid(void)
{
    return g_bias_memory_cache.valid;
}

/**
 * @brief 将当前RAM快照复制到输出结构体
 * @param out_memory 输出结构体指针
 * @retval 0 成功，-1 参数错误
 */
int8_t BiasMemory_Load(BiasMemory_t *out_memory)
{
    if (out_memory == NULL)
    {
        return -1;
    }

    *out_memory = g_bias_memory_cache;
    return 0;
}

/**
 * @brief 将完整快照保存到RAM缓存
 * @param memory 要保存的零偏快照指针
 * @retval 0 成功，-1 参数错误或数据无效
 * @note 只有valid字段为1的快照才会被保存
 */
int8_t BiasMemory_Save(const BiasMemory_t *memory)
{
    if (memory == NULL || memory->valid == 0U)
    {
        return -1;
    }

    g_bias_memory_cache = *memory;
    return 0;
}

/**
 * @brief 显式使缓存无效化
 * @details 预留给未来的会话管理/NVM同步使用
 */
void BiasMemory_Invalidate(void)
{
    memset(&g_bias_memory_cache, 0, sizeof(g_bias_memory_cache));
}
