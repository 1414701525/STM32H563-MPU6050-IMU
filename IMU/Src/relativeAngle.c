/**
 * @file relativeAngle.c
 * @brief 相对变化角计算模块
 * @details 该模块使用泄漏积分器计算陀螺仪的相对变化角，
 *          用于描述最近一段时间内的角度变化趋势。
 *
 * 核心算法：
 * - 使用泄漏积分器代替传统无限积分
 * - 角速度归零后，变化角自然回归到零
 * - 支持预测角输出，补偿系统延迟
 *
 * 应用场景：
 * - 短时运动趋势检测
 * - 稳定控制中的前馈补偿
 * - 运动方向预判
 *
 * @note 输出变化角有幅度限制，防止异常值
 */

#include "relativeAngle.h"

#include <stddef.h>
#include <string.h>

/** @brief 默认回零时间常数，单位秒 */
#define RELATIVE_ANGLE_DEFAULT_TAU_SEC (0.20f)
/** @brief 默认预测前视时间，单位秒 */
#define RELATIVE_ANGLE_DEFAULT_PREDICT_SEC (0.008f)
/** @brief 默认角度输出限幅，单位度 */
#define RELATIVE_ANGLE_DEFAULT_LIMIT_DEG (30.0f)
/** @brief 最小允许采样周期，单位秒 */
#define RELATIVE_ANGLE_MIN_DT (0.0001f)
/** @brief 最大允许采样周期，单位秒 */
#define RELATIVE_ANGLE_MAX_DT (1.0f)

/**
 * @brief 将数值限制在指定范围内
 * @param value 待限幅的值
 * @param min_value 最小值
 * @param max_value 最大值
 * @retval 限幅后的值
 */
static float RelativeAngle_Clamp(float value, float min_value, float max_value)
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
 * @brief 正参数保护，若值无效则返回默认值
 * @param value 待检查的值
 * @param fallback 回退默认值
 * @retval 若value > 0则返回value，否则返回fallback
 */
static float RelativeAngle_PositiveOrDefault(float value, float fallback)
{
    if (value > 0.0f)
    {
        return value;
    }
    return fallback;
}

/**
 * @brief 获取有效的采样周期
 * @param dt 输入采样周期
 * @retval 有效的采样周期，若输入无效则返回最小值
 * @note 防止异常采样周期导致状态异常
 */
static float RelativeAngle_GetDt(float dt)
{
    if (dt >= RELATIVE_ANGLE_MIN_DT && dt <= RELATIVE_ANGLE_MAX_DT)
    {
        return dt;
    }
    return RELATIVE_ANGLE_MIN_DT;
}

/**
 * @brief 设置默认配置参数
 * @param config 配置结构体指针
 * @note 默认参数说明:
 *       - 角度限幅: 30度
 *       - 回零时间常数: 0.2秒
 *       - 预测前视时间: 8毫秒
 */
void RelativeAngle_SetDefaultConfig(RelativeAngleConfig_t *config)
{
    if (config == NULL)
    {
        return;
    }

    memset(config, 0, sizeof(*config));
    config->angle_limit_x = RELATIVE_ANGLE_DEFAULT_LIMIT_DEG;
    config->angle_limit_y = RELATIVE_ANGLE_DEFAULT_LIMIT_DEG;
    config->return_tau_sec = RELATIVE_ANGLE_DEFAULT_TAU_SEC;
    config->predict_time_sec = RELATIVE_ANGLE_DEFAULT_PREDICT_SEC;
}

/**
 * @brief 初始化相对变化角状态机
 * @param state 状态结构体指针
 * @param config 配置参数指针
 * @retval 0成功，-1参数错误或配置无效
 */
int8_t RelativeAngle_Init(RelativeAngleState_t *state, const RelativeAngleConfig_t *config)
{
    if (state == NULL || config == NULL)
    {
        return -1;
    }

    if (config->angle_limit_x <= 0.0f ||
        config->angle_limit_y <= 0.0f ||
        config->return_tau_sec <= 0.0f ||
        config->predict_time_sec < 0.0f)
    {
        return -1;
    }

    memset(state, 0, sizeof(*state));
    state->config = *config;
    state->is_init = 1U;
    return 0;
}

/**
 * @brief 重置变化角状态
 * @param state 状态结构体指针
 * @retval 0成功，-1参数错误
 * @note 清零变化角和输出
 */
int8_t RelativeAngle_Reset(RelativeAngleState_t *state)
{
    if (state == NULL)
    {
        return -1;
    }

    state->angle_state_x = 0.0f;
    state->angle_state_y = 0.0f;
    memset(&state->output, 0, sizeof(state->output));
    return 0;
}

/**
 * @brief 更新相对变化角
 * @param state 状态结构体指针
 * @param gyro_x_deg_s X轴角速度，单位deg/s
 * @param gyro_y_deg_s Y轴角速度，单位deg/s
 * @param dt 采样周期，单位秒
 * @retval 0成功，-1参数错误或未初始化
 * @note 使用泄漏积分: angle = leak * angle + gyro * dt
 *       其中 leak = tau / (tau + dt)
 */
int8_t RelativeAngle_Update(RelativeAngleState_t *state, float gyro_x_deg_s, float gyro_y_deg_s, float dt)
{
    float sample_dt;
    float tau;
    float leak;
    float predicted_angle_x;
    float predicted_angle_y;

    if (state == NULL || state->is_init == 0U)
    {
        return -1;
    }

    sample_dt = RelativeAngle_GetDt(dt);
    tau = RelativeAngle_PositiveOrDefault(state->config.return_tau_sec,
                                          RELATIVE_ANGLE_DEFAULT_TAU_SEC);

    /*
     * 泄漏积分只保留最近一小段运动历史：
     * leak = tau / (tau + dt)
     * 这样角速度回到 0 后，变化角会自然回到 0，
     * 不会像无限积分那样长期累积漂移。
     */
    leak = tau / (tau + sample_dt);

    state->angle_state_x = leak * state->angle_state_x + gyro_x_deg_s * sample_dt;
    state->angle_state_y = leak * state->angle_state_y + gyro_y_deg_s * sample_dt;

    /* angle_x / angle_y 是当前时刻的实时变化角输出。 */
    state->output.angle_x = RelativeAngle_Clamp(state->angle_state_x,
                                                -state->config.angle_limit_x,
                                                state->config.angle_limit_x);
    state->output.angle_y = RelativeAngle_Clamp(state->angle_state_y,
                                                -state->config.angle_limit_y,
                                                state->config.angle_limit_y);

    /*
     * 预测角 = 当前变化角 + 角速度 * 前视时间。
     * 这用于后级补偿层对齐采样、计算和执行链路延迟。
     */
    predicted_angle_x = state->output.angle_x +
                        gyro_x_deg_s * state->config.predict_time_sec;
    predicted_angle_y = state->output.angle_y +
                        gyro_y_deg_s * state->config.predict_time_sec;

    state->output.angle_pred_x = RelativeAngle_Clamp(predicted_angle_x,
                                                     -state->config.angle_limit_x,
                                                     state->config.angle_limit_x);
    state->output.angle_pred_y = RelativeAngle_Clamp(predicted_angle_y,
                                                     -state->config.angle_limit_y,
                                                     state->config.angle_limit_y);

    return 0;
}

/**
 * @brief 获取当前输出
 * @param state 状态结构体指针
 * @param output 输出结构体指针
 * @retval 0成功，-1参数错误或未初始化
 */
int8_t RelativeAngle_GetOutput(const RelativeAngleState_t *state, RelativeAngleOutput_t *output)
{
    if (state == NULL || output == NULL || state->is_init == 0U)
    {
        return -1;
    }

    *output = state->output;
    return 0;
}
