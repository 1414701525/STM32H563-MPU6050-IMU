/**
 * @file doubleIntegral.c
 * @brief 陀螺仪零漂在线补偿模块
 * @details 该模块实现了基于双路滤波器的陀螺仪零漂在线估计算法。
 *
 * 核心算法架构：
 * 1) 固定零偏 + 温度前馈补偿
 * 2) 双路滤波：输出支路(快速响应) + 检测支路(稳健观测)
 * 3) 静止置信度(static_conf)描述当前静止程度
 * 4) 学习权重(learn_weight)控制零偏更新强度
 * 5) 目标零偏(bias_target) + 在线零偏(bias_online) + 变化率限制
 * 6) 最终输出: final_gyro = output_lp - bias_online
 *
 * 状态机设计：
 * - 状态0(moving): 运动状态，几乎不学习
 * - 状态1(transition): 过渡状态，谨慎跟踪已有目标
 * - 状态2(static): 静止状态，允许更新零偏目标
 *
 * @note 每个陀螺仪轴需要独立的实例
 */

#include "doubleIntegral.h"

#include <stddef.h>
#include <string.h>

/** @brief 默认采样周期，单位秒 */
#define ZERO_DRIFT_DEFAULT_DT (0.01f)
/** @brief 最小允许采样周期，单位秒 */
#define ZERO_DRIFT_MIN_DT (0.0001f)
/** @brief 最大允许采样周期，单位秒 */
#define ZERO_DRIFT_MAX_DT (1.0f)

/**
 * @brief 将数值限制在指定范围内
 * @param value 待限幅的值
 * @param min_value 最小值
 * @param max_value 最大值
 * @retval 限幅后的值
 */
static float ZeroDriftComp_Clamp(float value, float min_value, float max_value)
{
    if (value < min_value)
    {
        return min_value;
    }
    if (value > max_value)
    {
        return max_value;
    }
    return value;
}

/**
 * @brief 计算绝对值
 * @param value 输入值
 * @retval 绝对值
 */
static float ZeroDriftComp_Abs(float value)
{
    return (value >= 0.0f) ? value : -value;
}

/**
 * @brief 正数保护，若值无效则返回默认值
 * @param value 待检查的值
 * @param fallback 回退默认值
 * @retval 若value > 0则返回value，否则返回fallback
 */
static float ZeroDriftComp_PositiveOrDefault(float value, float fallback)
{
    if (value > 0.0f)
    {
        return value;
    }
    return fallback;
}

/**
 * @brief Alpha参数保护，确保在(0,1]范围内
 * @param alpha 低通滤波系数
 * @param fallback 回退默认值
 * @retval 若alpha在(0,1]范围内则返回alpha，否则返回fallback
 */
static float ZeroDriftComp_AlphaOrDefault(float alpha, float fallback)
{
    if (alpha > 0.0f && alpha <= 1.0f)
    {
        return alpha;
    }
    return fallback;
}

/**
 * @brief 平滑系数保护，确保在[0,1)范围内
 * @param alpha 平滑系数
 * @param fallback 回退默认值
 * @retval 若alpha在[0,1)范围内则返回alpha，否则返回fallback
 */
static float ZeroDriftComp_SmoothOrDefault(float alpha, float fallback)
{
    if (alpha >= 0.0f && alpha < 1.0f)
    {
        return alpha;
    }
    return fallback;
}

/**
 * @brief 衰减系数保护，确保在[0,1]范围内
 * @param decay 衰减系数
 * @param fallback 回退默认值
 * @retval 若decay在[0,1]范围内则返回decay，否则返回fallback
 */
static float ZeroDriftComp_DecayOrDefault(float decay, float fallback)
{
    if (decay >= 0.0f && decay <= 1.0f)
    {
        return decay;
    }
    return fallback;
}

/**
 * @brief 获取有效的采样周期
 * @param dt_in 输入采样周期
 * @param fallback_dt 回退采样周期
 * @retval 有效的采样周期，若输入无效则使用回退值或默认值
 */
static float ZeroDriftComp_GetDt(float dt_in, float fallback_dt)
{
    if (dt_in >= ZERO_DRIFT_MIN_DT && dt_in <= ZERO_DRIFT_MAX_DT)
    {
        return dt_in;
    }
    if (fallback_dt >= ZERO_DRIFT_MIN_DT && fallback_dt <= ZERO_DRIFT_MAX_DT)
    {
        return fallback_dt;
    }
    return ZERO_DRIFT_DEFAULT_DT;
}

/**
 * @brief 计算温度相关的零偏补偿值
 * @param comp 零漂补偿实例指针
 * @param temperature 当前温度，单位摄氏度
 * @retval 温度补偿值，单位deg/s
 * @note 使用仿射温度模型: temp_bias = b0 + b1 * (T - T_ref)
 */
static float ZeroDriftComp_TempBias(const ZeroDriftComp_t *comp, float temperature)
{
    if (comp->config.temp_enable == 0U)
    {
        return 0.0f;
    }

    return comp->config.temp_b0 +
           comp->config.temp_b1 * (temperature - comp->config.temp_ref);
}

/**
 * @brief 计算静止置信度
 * @param comp 零漂补偿实例指针
 * @param detect_gyro 检测支路低通后的角速度
 * @param motion_metric 运动度量值(高通幅值或运动能量)
 * @param first_integral 一次积分值(仅用于调试观察)
 * @retval 静止置信度，范围[0,1]，值越大表示越静止
 * @note 置信度 = c1 * c2，其中:
 *       c1 = 1 - |detect_gyro| / gyro_thresh
 *       c2 = 1 - |motion_metric| / motion_thresh
 */
static float ZeroDriftComp_ComputeStaticConf(const ZeroDriftComp_t *comp,
                                             float detect_gyro,
                                             float motion_metric,
                                             float first_integral)
{
    float c1;
    float c2;
    float th_gyro = ZeroDriftComp_PositiveOrDefault(comp->config.stationary_gyro_thresh, 1.00f);
    float th_motion = ZeroDriftComp_PositiveOrDefault(comp->config.stationary_motion_thresh,
                                                      ZeroDriftComp_PositiveOrDefault(comp->config.stationary_hp_thresh, 0.08f));

    (void)first_integral;

    c1 = 1.0f - ZeroDriftComp_Abs(detect_gyro) / th_gyro;
    c2 = 1.0f - ZeroDriftComp_Abs(motion_metric) / th_motion;
    c1 = ZeroDriftComp_Clamp(c1, 0.0f, 1.0f);
    c2 = ZeroDriftComp_Clamp(c2, 0.0f, 1.0f);

    return c1 * c2;
}

/**
 * @brief 计算学习权重
 * @param comp 零漂补偿实例指针
 * @retval 学习权重，范围[0,1]，由静止置信度直接映射
 * @note 运动阶段几乎不学习，避免在动态过程中污染零偏估计
 */
static float ZeroDriftComp_ComputeLearnWeight(const ZeroDriftComp_t *comp)
{
    return ZeroDriftComp_Clamp(comp->static_conf, 0.0f, 1.0f);
}

/**
 * @brief 变化率限制，限制单步变化幅度
 * @param current 当前值
 * @param target 目标值
 * @param max_step 允许的最大单步变化量
 * @retval 受限后的新值
 */
static float ZeroDriftComp_RateLimit(float current, float target, float max_step)
{
    float delta = target - current;

    if (max_step <= 0.0f)
    {
        return current;
    }

    if (delta > max_step)
    {
        delta = max_step;
    }
    else if (delta < -max_step)
    {
        delta = -max_step;
    }

    return current + delta;
}

/**
 * @brief 更新运动状态机
 * @param comp 零漂补偿实例指针
 * @note 状态转换逻辑:
 *       - 状态2(静止) -> 状态1(过渡): 置信度 < 0.50
 *       - 状态1(过渡) -> 状态2(静止): 置信度 >= 0.68
 *       - 状态1(过渡) -> 状态0(运动): 置信度 < 0.12
 *       - 状态0(运动) -> 状态1(过渡): 置信度 >= 0.28
 *       滞回设计防止状态在边界频繁切换
 */
static void ZeroDriftComp_UpdateMotionState(ZeroDriftComp_t *comp)
{
    float conf = comp->static_conf;

    if (comp->motion_state == 2U)
    {
        if (conf < 0.50f)
        {
            comp->motion_state = 1U;
        }
        return;
    }

    if (comp->motion_state == 1U)
    {
        if (conf >= 0.68f)
        {
            comp->motion_state = 2U;
        }
        else if (conf < 0.12f)
        {
            comp->motion_state = 0U;
        }
        return;
    }

    if (conf >= 0.28f)
    {
        comp->motion_state = 1U;
    }
}

/**
 * @brief 更新零偏观测器，学习并跟踪零偏
 * @param comp 零漂补偿实例指针
 * @param dt 采样周期，单位秒
 * @note 核心学习逻辑:
 *       1. 慢速残差追踪低频零偏证据
 *       2. 仅在静止状态且置信度足够高时更新目标零偏
 *       3. 在线零偏以受限速率跟踪目标零偏
 */
static void ZeroDriftComp_UpdateBiasObserver(ZeroDriftComp_t *comp, float dt)
{
    float k_static = ZeroDriftComp_PositiveOrDefault(comp->config.k_bias_static, 0.55f);
    float k_motion = ZeroDriftComp_PositiveOrDefault(comp->config.k_bias_motion, 0.01f);
    float slow_alpha = ZeroDriftComp_AlphaOrDefault(comp->config.residual_slow_alpha, 0.05f);
    float rate_static = ZeroDriftComp_PositiveOrDefault(comp->config.bias_rate_limit_static, 1.20f);
    float rate_motion = ZeroDriftComp_PositiveOrDefault(comp->config.bias_rate_limit_motion, 0.03f);
    float learn_threshold = ZeroDriftComp_Clamp(comp->config.static_learn_threshold, 0.0f, 1.0f);
    float state_blend = 0.0f;
    uint8_t allow_target_update = 0U;

    /* residual_slow is the only evidence allowed to drive bias_target learning. */
    comp->residual_slow += slow_alpha * (comp->residual - comp->residual_slow);

    if (comp->motion_state == 2U && comp->static_conf >= learn_threshold)
    {
        allow_target_update = 1U;
        state_blend = comp->static_conf;
    }
    else if (comp->motion_state == 1U)
    {
        state_blend = 0.35f * comp->static_conf;
    }

    comp->k_eff = k_motion + (k_static - k_motion) * state_blend;

    if (allow_target_update != 0U)
    {
        float learning = comp->k_eff * comp->learn_weight * comp->residual_slow * dt;

        comp->bias_target += learning;
        comp->bias_target = ZeroDriftComp_Clamp(comp->bias_target,
                                                -comp->config.bias_target_max,
                                                comp->config.bias_target_max);
    }

    comp->rate_limit_eff = rate_motion + (rate_static - rate_motion) * state_blend;
    comp->bias_online = ZeroDriftComp_RateLimit(comp->bias_online,
                                                comp->bias_target,
                                                comp->rate_limit_eff * dt);
}

/**
 * @brief 设置默认配置参数
 * @param config 配置结构体指针
 * @note 默认参数说明:
 *       - 输出低通alpha=0.55: 较快响应
 *       - 检测低通alpha=0.10: 稳健观测
 *       - 高通alpha=0.97: 提取运动分量
 *       - 静止阈值: gyro=1.0deg/s, motion=0.08
 */
void ZeroDriftComp_SetDefaultConfig(ZeroDriftConfig_t *config)
{
    if (config == NULL)
    {
        return;
    }

    memset(config, 0, sizeof(*config));

    config->fixed_zero_bias = 0.0f;
    config->temp_enable = 0U;
    config->temp_ref = 25.0f;
    config->temp_b0 = 0.0f;
    config->temp_b1 = 0.0f;

    /* Output path faster, detect path steadier, learning path slowest. */
    config->out_lp_alpha = 0.55f;
    config->det_lp_alpha = 0.10f;
    config->hp_alpha = 0.97f;
    config->motion_energy_alpha = 0.08f;

    config->stationary_gyro_thresh = 1.00f;
    config->stationary_motion_thresh = 0.08f;
    config->confidence_alpha = 0.88f;
    config->static_learn_threshold = 0.60f;

    /* first_integral kept only as debug / observation evidence */
    config->integral1_decay = 0.995f;
    config->integral1_max = 3.0f;

    config->residual_slow_alpha = 0.05f;
    config->k_bias_static = 0.55f;
    config->k_bias_motion = 0.01f;
    config->bias_target_max = 1.50f;
    config->bias_rate_limit_static = 1.20f;
    config->bias_rate_limit_motion = 0.03f;

    /* deprecated alias */
    config->stationary_hp_thresh = config->stationary_motion_thresh;
    config->dt = ZERO_DRIFT_DEFAULT_DT;
}

/**
 * @brief 初始化零漂补偿模块
 * @param comp 零漂补偿实例指针
 * @param config 配置参数指针
 * @param fixed_bias 固定零偏值，单位deg/s
 * @retval 0成功，-1参数错误或配置无效
 * @note 初始化后会合并config中的fixed_zero_bias与传入的fixed_bias
 */
int8_t ZeroDriftComp_Init(ZeroDriftComp_t *comp, const ZeroDriftConfig_t *config, float fixed_bias)
{
    if (comp == NULL || config == NULL)
    {
        return -1;
    }

    if (config->out_lp_alpha <= 0.0f || config->out_lp_alpha > 1.0f ||
        config->det_lp_alpha <= 0.0f || config->det_lp_alpha > 1.0f ||
        config->hp_alpha <= 0.0f || config->hp_alpha > 1.0f ||
        config->motion_energy_alpha <= 0.0f || config->motion_energy_alpha > 1.0f ||
        config->stationary_gyro_thresh <= 0.0f ||
        ZeroDriftComp_PositiveOrDefault(config->stationary_motion_thresh,
                                        config->stationary_hp_thresh) <= 0.0f ||
        config->confidence_alpha < 0.0f || config->confidence_alpha >= 1.0f ||
        config->static_learn_threshold < 0.0f || config->static_learn_threshold > 1.0f ||
        config->integral1_decay < 0.0f || config->integral1_decay > 1.0f ||
        config->integral1_max <= 0.0f ||
        config->residual_slow_alpha <= 0.0f || config->residual_slow_alpha > 1.0f ||
        config->k_bias_static <= 0.0f ||
        config->k_bias_motion <= 0.0f ||
        config->k_bias_motion > config->k_bias_static ||
        config->bias_target_max <= 0.0f ||
        config->bias_rate_limit_static <= 0.0f ||
        config->bias_rate_limit_motion <= 0.0f ||
        config->bias_rate_limit_motion > config->bias_rate_limit_static)
    {
        return -1;
    }

    memset(comp, 0, sizeof(*comp));

    comp->config = *config;
    comp->config.stationary_motion_thresh = ZeroDriftComp_PositiveOrDefault(comp->config.stationary_motion_thresh,
                                                                            comp->config.stationary_hp_thresh);
    comp->config.stationary_hp_thresh = comp->config.stationary_motion_thresh;

    comp->fixed_zero_bias = comp->config.fixed_zero_bias + fixed_bias;
    comp->config.fixed_zero_bias = comp->fixed_zero_bias;
    comp->enable_fixed_comp = 1U;
    comp->motion_state = 0U;
    comp->last_dt = ZeroDriftComp_GetDt(comp->config.dt, ZERO_DRIFT_DEFAULT_DT);
    comp->is_init = 1U;

    return 0;
}

/**
 * @brief 零漂补偿主更新函数(扩展版)
 * @param comp 零漂补偿实例指针
 * @param raw_gyro 原始角速度，单位deg/s
 * @param temperature 当前温度，单位摄氏度
 * @param dt 采样周期，单位秒
 * @retval 补偿后的角速度，单位deg/s
 * @note 处理流程:
 *       1. 固定零偏补偿
 *       2. 温度零偏补偿
 *       3. 双路滤波(输出支路+检测支路)
 *       4. 静止置信度计算
 *       5. 状态机更新
 *       6. 零偏观测器更新
 *       7. 输出最终补偿后的角速度
 */
float ZeroDriftComp_UpdateEx(ZeroDriftComp_t *comp, float raw_gyro, float temperature, float dt)
{
    float sample_dt;
    float gyro_after_fixed;
    float gyro_after_temp;
    float out_alpha;
    float det_alpha;
    float hp_alpha;
    float motion_alpha;
    float conf_alpha;
    float decay_i1;
    float motion_metric;

    if (comp == NULL || comp->is_init == 0U)
    {
        return raw_gyro;
    }

    sample_dt = ZeroDriftComp_GetDt(dt, comp->config.dt);
    comp->last_dt = sample_dt;

    gyro_after_fixed = raw_gyro - comp->fixed_zero_bias;
    comp->temp_bias = ZeroDriftComp_TempBias(comp, temperature);
    gyro_after_temp = gyro_after_fixed - comp->temp_bias;

    if (comp->has_first_sample == 0U)
    {
        comp->output_lp = gyro_after_temp;
        comp->detect_lp = gyro_after_temp;
        comp->detect_hp = 0.0f;
        comp->last_detect_input = gyro_after_temp;
        comp->residual = 0.0f;
        comp->residual_slow = 0.0f;
        comp->has_first_sample = 1U;
    }

    out_alpha = ZeroDriftComp_AlphaOrDefault(comp->config.out_lp_alpha, 0.55f);
    det_alpha = ZeroDriftComp_AlphaOrDefault(comp->config.det_lp_alpha, 0.10f);
    hp_alpha = ZeroDriftComp_AlphaOrDefault(comp->config.hp_alpha, 0.97f);
    motion_alpha = ZeroDriftComp_AlphaOrDefault(comp->config.motion_energy_alpha, 0.08f);
    conf_alpha = ZeroDriftComp_SmoothOrDefault(comp->config.confidence_alpha, 0.88f);
    decay_i1 = ZeroDriftComp_DecayOrDefault(comp->config.integral1_decay, 0.995f);

    /* output branch */
    comp->output_lp += out_alpha * (gyro_after_temp - comp->output_lp);

    /* detect branch */
    comp->detect_lp += det_alpha * (gyro_after_temp - comp->detect_lp);
    comp->detect_hp = hp_alpha * (comp->detect_hp + gyro_after_temp - comp->last_detect_input);
    comp->last_detect_input = gyro_after_temp;
    comp->hp_motion = ZeroDriftComp_Abs(comp->detect_hp);
    comp->motion_energy += motion_alpha * (comp->hp_motion - comp->motion_energy);

    /* residual / debug integral */
    comp->residual = comp->detect_lp - comp->bias_online;
    comp->first_integral = comp->first_integral * decay_i1 + comp->residual * sample_dt;
    comp->first_integral = ZeroDriftComp_Clamp(comp->first_integral,
                                               -comp->config.integral1_max,
                                               comp->config.integral1_max);

    motion_metric = (comp->hp_motion > comp->motion_energy) ? comp->hp_motion : comp->motion_energy;
    comp->static_conf_raw = ZeroDriftComp_ComputeStaticConf(comp,
                                                            comp->detect_lp,
                                                            motion_metric,
                                                            comp->first_integral);
    comp->static_conf = conf_alpha * comp->static_conf +
                        (1.0f - conf_alpha) * comp->static_conf_raw;
    comp->static_conf = ZeroDriftComp_Clamp(comp->static_conf, 0.0f, 1.0f);

    /* learn_weight intentionally stays as a direct mapping of static_conf. */
    comp->learn_weight = ZeroDriftComp_ComputeLearnWeight(comp);

    ZeroDriftComp_UpdateMotionState(comp);
    ZeroDriftComp_UpdateBiasObserver(comp, sample_dt);

    comp->final_gyro = comp->output_lp - comp->bias_online;

    /* deprecated aliases kept for old debug readers */
    comp->confidence_raw = comp->static_conf_raw;
    comp->confidence_filt = comp->static_conf;
    comp->confidence_bias_update = comp->learn_weight;

    return comp->final_gyro;
}

/**
 * @brief 零漂补偿主更新函数(简化版)
 * @param comp 零漂补偿实例指针
 * @param raw_gyro 原始角速度，单位deg/s
 * @retval 补偿后的角速度，单位deg/s
 * @note 使用config中的temp_ref和dt作为默认值
 */
float ZeroDriftComp_Update(ZeroDriftComp_t *comp, float raw_gyro)
{
    if (comp == NULL)
    {
        return raw_gyro;
    }

    return ZeroDriftComp_UpdateEx(comp,
                                  raw_gyro,
                                  comp->config.temp_ref,
                                  comp->config.dt);
}

/**
 * @brief 重置零漂补偿状态
 * @param comp 零漂补偿实例指针
 * @retval 0成功，-1参数错误
 * @note 清零所有状态变量，保留配置参数
 */
int8_t ZeroDriftComp_Reset(ZeroDriftComp_t *comp)
{
    if (comp == NULL)
    {
        return -1;
    }

    comp->output_lp = 0.0f;
    comp->detect_lp = 0.0f;
    comp->detect_hp = 0.0f;
    comp->last_detect_input = 0.0f;
    comp->hp_motion = 0.0f;
    comp->motion_energy = 0.0f;

    comp->residual = 0.0f;
    comp->residual_slow = 0.0f;
    comp->first_integral = 0.0f;

    comp->bias_target = 0.0f;
    comp->bias_online = 0.0f;

    comp->static_conf_raw = 0.0f;
    comp->static_conf = 0.0f;
    comp->learn_weight = 0.0f;

    comp->temp_bias = 0.0f;
    comp->final_gyro = 0.0f;
    comp->k_eff = 0.0f;
    comp->rate_limit_eff = 0.0f;

    comp->motion_state = 0U;
    comp->has_first_sample = 0U;

    comp->confidence_raw = 0.0f;
    comp->confidence_filt = 0.0f;
    comp->confidence_bias_update = 0.0f;

    /* deprecated states kept only for compatibility */
    comp->second_integral = 0.0f;
    comp->pid_integral = 0.0f;
    comp->drift_dir = 0;
    comp->last_drift_dir = 0;
    comp->drift_dir_counter = 0U;
    comp->stationary_counter = 0U;
    comp->motion_counter = 0U;
    comp->last_compensation = 0.0f;

    comp->last_dt = ZeroDriftComp_GetDt(comp->config.dt, ZERO_DRIFT_DEFAULT_DT);
    return 0;
}

/**
 * @brief 获取当前零偏估计值
 * @param comp 零漂补偿实例指针
 * @param bias 零偏值输出指针，单位deg/s
 * @param dir 零偏方向输出指针(1:正向, 0:零, -1:负向)
 * @retval 0成功，-1参数错误
 */
int8_t ZeroDriftComp_GetBias(ZeroDriftComp_t *comp, float *bias, int8_t *dir)
{
    if (comp == NULL || bias == NULL || dir == NULL)
    {
        return -1;
    }

    *bias = comp->bias_online;
    if (comp->bias_online > 0.0f)
    {
        *dir = 1;
    }
    else if (comp->bias_online < 0.0f)
    {
        *dir = -1;
    }
    else
    {
        *dir = 0;
    }
    return 0;
}

/**
 * @brief 获取调试信息
 * @param comp 零漂补偿实例指针
 * @param debug 调试信息输出指针
 * @retval 0成功，-1参数错误
 * @note 用于观察算法内部状态，包括各支路输出、置信度、零偏等
 */
int8_t ZeroDriftComp_GetDebug(const ZeroDriftComp_t *comp, ZeroDriftDebug_t *debug)
{
    if (comp == NULL || debug == NULL)
    {
        return -1;
    }

    debug->final_gyro = comp->final_gyro;
    debug->output_branch = comp->output_lp;
    debug->detect_gyro = comp->detect_lp;
    debug->temp_bias = comp->temp_bias;

    debug->static_conf_raw = comp->static_conf_raw;
    debug->static_conf = comp->static_conf;
    debug->learn_weight = comp->learn_weight;

    debug->residual = comp->residual;
    debug->residual_slow = comp->residual_slow;
    debug->first_integral = comp->first_integral;
    debug->hp_motion = comp->hp_motion;
    debug->motion_energy = comp->motion_energy;

    debug->k_eff = comp->k_eff;
    debug->rate_limit_eff = comp->rate_limit_eff;
    debug->bias_target = comp->bias_target;
    debug->bias_online = comp->bias_online;
    debug->motion_state = comp->motion_state;

    debug->confidence_static_raw = debug->static_conf_raw;
    debug->confidence_static = debug->static_conf;
    debug->confidence_bias_update = debug->learn_weight;

    return 0;
}
