/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : Main program body
 ******************************************************************************
 * @attention
 *
 * Copyright (c) 2026 STMicroelectronics.
 * All rights reserved.
 *
 * This software is licensed under terms that can be found in the LICENSE file
 * in the root directory of this software component.
 * If no LICENSE file comes with this software, it is provided AS-IS.
 *
 ******************************************************************************
 */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "i2c.h"
#include "icache.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
#include "../../IMU/Inc/IMU_HAL.h"
// #include "../../IMU/Inc/IMU_BiasCalib.h"
#include "../../IMU/Inc/biasMemory.h"
#include "../../IMU/Inc/doubleIntegral.h"
#include "../../IMU/Inc/zeroDriftProfile.h" // 参数转换
#include "../../IMU/Inc/gyroStartupCalib.h" // 启动标定
#include "../../IMU/Inc/relativeAngle.h"    // 相对角计算
#include "../../Drivers/imu/mpu6050/inc/MPU6050_Fun.h"
#include "../../Drivers/imu/mpu6050/inc/MPU6050_reg.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

// 定时采样中断标志
extern uint8_t GetSampleFlag(void);
extern void ClearSampleFlag(void);

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/*                        采样率与时间基准配置                                 */

/** @brief IMU采样频率，单位Hz */
#define IMU_SAMPLE_RATE_HZ 100.0

/** @brief IMU采样周期，单位秒，由采样频率计算得出 */
#define IMU_SAMPLE_DT_SEC (1.0 / IMU_SAMPLE_RATE_HZ)

/** @brief 调试窗口样本数，用于1秒统计输出，等于采样率 */
#define ANGLE_DEBUG_WINDOW_SAMPLES ((uint32_t)IMU_SAMPLE_RATE_HZ)

/*                        启动校准模式配置                                     */

/*
 * 启动校准模式开关：
 * 0 -> 跳过启动校准，始终使用下面的 MANUAL_FIXED_BIAS_X/Y
 * 1 -> 上电后执行启动静止校准；若某轴校准有效，则该轴使用校准 bias，
 *      若无效，则该轴自动回退到手动 bias
 */
#define USE_GYRO_STARTUP_CALIB 0

/*============================================================================*/
/*                        手动固定零偏配置                                     */
/*============================================================================*/

/** @brief X轴手动固定零偏值，单位deg/s
 *  @note 当USE_GYRO_STARTUP_CALIB=0或启动校准失败时使用此值
 */
#define MANUAL_FIXED_BIAS_X (-4.56f)

/** @brief Y轴手动固定零偏值，单位deg/s
 *  @note 当USE_GYRO_STARTUP_CALIB=0或启动校准失败时使用此值
 */
#define MANUAL_FIXED_BIAS_Y (0.137f)

/*============================================================================*/
/*                        启动校准参数配置                                     */
/*============================================================================*/

/*
 * 启动校准参数：
 * - SAMPLE_TARGET: 目标静止样本数，当前 100 Hz 下 3 秒
 * - MAX_ATTEMPTS: 最大尝试次数，允许中途因运动被重置，当前约 15 秒上限
 */
/** @brief 启动校准目标样本数，约3秒@100Hz */
#define GYRO_STARTUP_CALIB_SAMPLE_TARGET ((uint32_t)(IMU_SAMPLE_RATE_HZ * 3.0f))

/** @brief 启动校准最大尝试次数，约15秒@100Hz */
#define GYRO_STARTUP_CALIB_MAX_ATTEMPTS ((uint32_t)(IMU_SAMPLE_RATE_HZ * 15.0f))

/*============================================================================*/
/*                        零漂补偿默认参数配置                                 */
/*============================================================================*/

/** @brief 默认陀螺仪噪声标准差，单位deg/s，用于静止阈值缩放 */
#define ZERO_DRIFT_DEFAULT_GYRO_NOISE_STD (0.20f)

/** @brief X轴默认运动噪声标准差，单位deg/s */
#define ZERO_DRIFT_DEFAULT_MOTION_NOISE_STD_X (0.03f)

/** @brief Y轴默认运动噪声标准差，单位deg/s */
#define ZERO_DRIFT_DEFAULT_MOTION_NOISE_STD_Y (0.04f)

/** @brief X轴静止置信度平滑时间常数，单位秒 */
#define ZERO_DRIFT_STATIC_CONF_TAU_X_SEC (0.053f)

/** @brief Y轴静止置信度平滑时间常数，单位秒 */
#define ZERO_DRIFT_STATIC_CONF_TAU_Y_SEC (0.073f)

/** @brief 温度补偿参考温度，单位摄氏度 */
#define ZERO_DRIFT_TEMP_REF_DEGC (25.0f)

/*============================================================================*/
/*                        相对角度模块参数配置                                 */
/*============================================================================*/

/** @brief 相对角度输出限幅，单位度 */
#define RELATIVE_ANGLE_LIMIT_DEG (90.0f)

/** @brief 相对角度回零时间常数，单位秒
 *  @note 角速度归零后，变化角按此时间常数指数衰减回零
 */
#define RELATIVE_ANGLE_RETURN_TAU_SEC (0.20f)

/** @brief 预测角前视时间，单位秒
 *  @note 用于补偿系统采样、计算和执行链路延迟
 */
#define RELATIVE_ANGLE_PREDICT_SEC (0.008f)

/*============================================================================*/
/*                        零偏存储参数配置                                     */
/*============================================================================*/

/** @brief 零偏保存的静止置信度阈值，范围[0,1]
 *  @note 只有当两轴静止置信度都超过此值时才考虑保存零偏
 */
#define BIAS_MEMORY_SAVE_STATIC_CONF_THRESH (0.92f)

/** @brief 判定零偏稳定的单步变化阈值，单位deg/s
 *  @note 连续多帧零偏变化小于此值才认为稳定
 */
#define BIAS_MEMORY_SAVE_STABLE_DELTA_DEG_S (0.003f)

/** @brief 避免重复保存的零偏变化阈值，单位deg/s
 *  @note 新零偏与已保存值差距大于此值才重新保存
 */
#define BIAS_MEMORY_RESAVE_DELTA_DEG_S (0.02f)

/** @brief 避免重复保存的置信度裕量
 *  @note 新置信度超过已保存值+此裕量才重新保存
 */
#define BIAS_MEMORY_RESAVE_CONF_MARGIN (0.02f)

/** @brief 零偏稳定所需的连续样本数，约0.5秒@100Hz */
#define BIAS_MEMORY_STABLE_SAMPLES ((uint32_t)(IMU_SAMPLE_RATE_HZ * 0.5f))

/*============================================================================*/
/*                        调试开关配置                                         */
/*============================================================================*/

/*
 * 相对角调试摘要开关：
 * 0 -> 关闭 1 秒窗口调试统计，避免额外串口输出
 * 1 -> 打开后可启用 RelativeAngleDebug_Update() 输出低频摘要
 */
#define ENABLE_RELATIVE_ANGLE_DEBUG_SUMMARY 0

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

COM_InitTypeDef BspCOMInit;

/* USER CODE BEGIN PV */

/*============================================================================*/
/*                        全局变量定义                                         */
/*============================================================================*/

/** @brief 零漂补偿实例数组，当前启用X/Y两轴，索引0=X轴，索引1=Y轴 */
ZeroDriftComp_t zero_drift_comp[3];

/** @brief IMU通信错误计数器 */
static uint32_t imu_error_count = 0;

/*============================================================================*/
/*                        调试数据结构定义                                     */
/*============================================================================*/

/**
 * @brief 相对角度调试窗口统计结构体
 * @details 用于收集一段时间内的角度数据并计算平均值，便于调试观察
 */
typedef struct
{
  uint32_t sample_count;  /* 累计样本数 */
  float sum_gyro_x;       /* X轴角速度累加和，单位deg/s */
  float sum_gyro_y;       /* Y轴角速度累加和，单位deg/s */
  float sum_angle_x;      /* X轴相对角累加和，单位deg */
  float sum_angle_y;      /* Y轴相对角累加和，单位deg */
  float sum_angle_pred_x; /* X轴预测角累加和，单位deg */
  float sum_angle_pred_y; /* Y轴预测角累加和，单位deg */
} RelativeAngleDebugWindow_t;

/**
 * @brief 零偏存储监视器结构体
 * @details 用于监视零偏稳定性，判断是否需要保存到存储器
 */
typedef struct
{
  float prev_bias_online_x;     /* 上一帧X轴在线零偏值 */
  float prev_bias_online_y;     /* 上一帧Y轴在线零偏值 */
  uint32_t stable_sample_count; /* 连续稳定样本计数 */
  uint8_t has_prev;             /* 是否已有上一帧数据 */
} BiasMemoryMonitor_t;

/**
 * @brief 零偏来源选择结果结构体
 * @details 记录最终选择的固定零偏值及其来源
 */
typedef struct
{
  float fixed_bias;   /* 选定的固定零偏值，单位deg/s */
  const char *source; /* 零偏来源字符串："manual"/"memory"/"startup" */
} BiasSourceSelection_t;

/*============================================================================*/
/*                        静态变量定义                                         */
/*============================================================================*/

/** @brief 相对角度计算状态机实例 */
static RelativeAngleState_t relative_angle = {0};

/** @brief 相对角度输出结果缓存 */
static RelativeAngleOutput_t relative_angle_output = {0};

/** @brief 零偏存储监视器实例 */
static BiasMemoryMonitor_t bias_memory_monitor = {0};

#if ENABLE_RELATIVE_ANGLE_DEBUG_SUMMARY
/** @brief 调试窗口统计实例(条件编译) */
static RelativeAngleDebugWindow_t relative_angle_debug = {0};
#endif

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/*============================================================================*/
/*                        私有函数原型声明                                     */
/*============================================================================*/

/**
 * @brief 初始化零漂补偿系统
 * @param startup_result_x X轴启动校准结果指针，可为NULL
 * @param startup_result_y Y轴启动校准结果指针，可为NULL
 */
static void ZeroDriftComp_InitSystem(const GyroStartupCalibResult_t *startup_result_x,
                                     const GyroStartupCalibResult_t *startup_result_y);

/**
 * @brief 执行陀螺仪启动校准
 * @param imu_instance IMU实例指针
 * @param imu_reg_seq 寄存器配置序列
 * @param reg_seq_len 配置序列长度
 * @param result_x X轴校准结果输出指针
 * @param result_y Y轴校准结果输出指针
 * @retval 0成功，-1失败
 */
static int8_t RunGyroStartupCalibration(const IMU_Instance_t *imu_instance,
                                        const IMU_RegCfg *imu_reg_seq,
                                        uint16_t reg_seq_len,
                                        GyroStartupCalibResult_t *result_x,
                                        GyroStartupCalibResult_t *result_y);

/**
 * @brief 根据条件保存零偏到存储器
 * @param imu_temp_c 当前IMU温度，单位摄氏度
 * @details 当零偏稳定且置信度足够高时自动保存
 */
static void BiasMemory_MaybeSave(float imu_temp_c);

#if ENABLE_RELATIVE_ANGLE_DEBUG_SUMMARY
/**
 * @brief 更新相对角度调试统计
 * @param window 调试窗口指针
 * @param state 相对角度状态指针
 * @param gyro_x_deg_s X轴角速度
 * @param gyro_y_deg_s Y轴角速度
 */
static void RelativeAngleDebug_Update(RelativeAngleDebugWindow_t *window,
                                      const RelativeAngleState_t *state,
                                      float gyro_x_deg_s,
                                      float gyro_y_deg_s);
#endif

/**
 * @brief 应用系统默认配置到零漂补偿配置结构
 * @param config 零漂补偿配置输出指针
 */
static void ZeroDriftConfig_ApplySystemDefaults(ZeroDriftConfig_t *config);

/**
 * @brief 构建单轴零漂补偿画像参数
 * @param profile 画像输出指针
 * @param motion_noise_std 运动噪声标准差
 * @param static_conf_tau_sec 静止置信度时间常数
 * @param startup_result 启动校准结果指针，可为NULL
 */
static void ZeroDriftProfile_BuildAxis(ZeroDriftProfile_t *profile,
                                       float motion_noise_std,
                                       float static_conf_tau_sec,
                                       const GyroStartupCalibResult_t *startup_result);

/**
 * @brief 应用系统默认配置到相对角度配置结构
 * @param config 相对角度配置输出指针
 */
static void RelativeAngleConfig_ApplySystemDefaults(RelativeAngleConfig_t *config);

/**
 * @brief 解析固定零偏来源
 * @param memory 零偏存储指针
 * @param memory_fixed_bias 存储中的零偏值
 * @param startup_result 启动校准结果指针
 * @param manual_fixed_bias 手动零偏值
 * @return 零偏来源选择结果
 * @details 优先级：存储 > 启动校准 > 手动
 */
static BiasSourceSelection_t ResolveFixedBiasSource(const BiasMemory_t *memory,
                                                    float memory_fixed_bias,
                                                    const GyroStartupCalibResult_t *startup_result,
                                                    float manual_fixed_bias);

/**
 * @brief 处理单帧IMU采样数据
 * @param imu_instance IMU实例指针
 * @param imu_reg_seq 寄存器配置序列
 * @param reg_seq_len 配置序列长度
 * @param gyro_data 原始数据输出指针
 * @param gyro_a_data 物理量数据输出指针
 * @param dt 采样周期
 * @retval 0成功，-1失败
 */
static int8_t ProcessImuSample(const IMU_Instance_t *imu_instance,
                               const IMU_RegCfg *imu_reg_seq,
                               uint16_t reg_seq_len,
                               IMU_DData_t *gyro_data,
                               IMU_AData_t *gyro_a_data,
                               double dt);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/*============================================================================*/
/*                        辅助函数实现                                         */
/*============================================================================*/

/**
 * @brief 将MPU6050原始温度值转换为摄氏度
 * @param temp_raw 原始温度ADC值
 * @retval 温度值，单位摄氏度
 * @note MPU6050温度换算公式：Temp(°C) = raw / 340 + 36.53
 */
static float MPU6050_TempRawToDegC(int16_t temp_raw)
{
  /* MPU6050 温度换算：Temp(°C) = raw / 340 + 36.53 */
  return ((float)temp_raw / 340.0f) + 36.53f;
}

/**
 * @brief 计算浮点数绝对值
 * @param value 输入值
 * @retval 绝对值
 */
static float Main_AbsFloat(float value)
{
  return (value >= 0.0f) ? value : -value;
}

/**
 * @brief 计算两个浮点数中的较小值
 * @param a 第一个值
 * @param b 第二个值
 * @retval 较小的值
 */
static float Main_MinFloat(float a, float b)
{
  return (a < b) ? a : b;
}

/**
 * @brief 重置零偏存储监视器状态
 * @param monitor 监视器指针
 * @note 清零所有状态变量，用于重新开始稳定性检测
 */
static void BiasMemoryMonitor_Reset(BiasMemoryMonitor_t *monitor)
{
  if (monitor == NULL)
  {
    return;
  }

  monitor->prev_bias_online_x = 0.0f;
  monitor->prev_bias_online_y = 0.0f;
  monitor->stable_sample_count = 0U;
  monitor->has_prev = 0U;
}

/**
 * @brief 根据条件保存零偏到存储器
 * @param imu_temp_c 当前IMU温度，单位摄氏度
 * @details 该函数实现零偏自动保存逻辑：
 *          1. 检查两轴是否都处于静止状态(motion_state=2)
 *          2. 检查两轴静止置信度是否都超过阈值
 *          3. 监视零偏稳定性(连续多帧变化小于阈值)
 *          4. 稳定后保存有效零偏到RAM缓存
 *          5. 避免重复保存相同零偏
 * @note 保存的是固定零偏和在线零偏的总和，即当前有效零偏
 */
static void BiasMemory_MaybeSave(float imu_temp_c)
{
  BiasMemory_t memory = {0};
  float current_confidence;
  float delta_online_x;
  float delta_online_y;
  float effective_bias_x;
  float effective_bias_y;

  /* 检查零漂补偿模块是否已初始化 */
  if (zero_drift_comp[0].is_init == 0U || zero_drift_comp[1].is_init == 0U)
  {
    return;
  }

  /* 检查是否处于静止状态且置信度足够高 */
  if (zero_drift_comp[0].motion_state != 2U ||
      zero_drift_comp[1].motion_state != 2U ||
      zero_drift_comp[0].static_conf < BIAS_MEMORY_SAVE_STATIC_CONF_THRESH ||
      zero_drift_comp[1].static_conf < BIAS_MEMORY_SAVE_STATIC_CONF_THRESH)
  {
    /* 不满足条件时重置稳定性检测 */
    BiasMemoryMonitor_Reset(&bias_memory_monitor);
    return;
  }

  /* 首帧初始化 */
  if (bias_memory_monitor.has_prev == 0U)
  {
    bias_memory_monitor.prev_bias_online_x = zero_drift_comp[0].bias_online;
    bias_memory_monitor.prev_bias_online_y = zero_drift_comp[1].bias_online;
    bias_memory_monitor.stable_sample_count = 0U;
    bias_memory_monitor.has_prev = 1U;
    return;
  }

  /* 计算零偏单步变化量 */
  delta_online_x = Main_AbsFloat(zero_drift_comp[0].bias_online - bias_memory_monitor.prev_bias_online_x);
  delta_online_y = Main_AbsFloat(zero_drift_comp[1].bias_online - bias_memory_monitor.prev_bias_online_y);

  /* 更新上一帧零偏值 */
  bias_memory_monitor.prev_bias_online_x = zero_drift_comp[0].bias_online;
  bias_memory_monitor.prev_bias_online_y = zero_drift_comp[1].bias_online;

  /* 稳定性检测：变化量小于阈值则累加计数，否则重置 */
  if (delta_online_x <= BIAS_MEMORY_SAVE_STABLE_DELTA_DEG_S &&
      delta_online_y <= BIAS_MEMORY_SAVE_STABLE_DELTA_DEG_S)
  {
    if (bias_memory_monitor.stable_sample_count < 0xFFFFFFFFU)
    {
      bias_memory_monitor.stable_sample_count++;
    }
  }
  else
  {
    bias_memory_monitor.stable_sample_count = 0U;
  }

  /* 未达到稳定样本数则返回 */
  if (bias_memory_monitor.stable_sample_count < BIAS_MEMORY_STABLE_SAMPLES)
  {
    return;
  }

  /*
   * 计算有效零偏 = 固定零偏 + 在线零偏
   * 这是当前系统认为的真实零偏估计值
   */
  effective_bias_x = zero_drift_comp[0].fixed_zero_bias + zero_drift_comp[0].bias_online;
  effective_bias_y = zero_drift_comp[1].fixed_zero_bias + zero_drift_comp[1].bias_online;
  current_confidence = Main_MinFloat(zero_drift_comp[0].static_conf, zero_drift_comp[1].static_conf);

  /* 加载已保存的零偏，检查是否需要重新保存 */
  (void)BiasMemory_Load(&memory);

  /* 如果零偏变化很小且置信度没有提升，则跳过保存 */
  if (memory.valid != 0U &&
      Main_AbsFloat(effective_bias_x - memory.bias_x) < BIAS_MEMORY_RESAVE_DELTA_DEG_S &&
      Main_AbsFloat(effective_bias_y - memory.bias_y) < BIAS_MEMORY_RESAVE_DELTA_DEG_S &&
      current_confidence <= (memory.confidence + BIAS_MEMORY_RESAVE_CONF_MARGIN))
  {
    return;
  }

  /* 保存新的零偏快照 */
  memory.bias_x = effective_bias_x;
  memory.bias_y = effective_bias_y;
  memory.temperature_degC = imu_temp_c;
  memory.timestamp_ms = HAL_GetTick();
  memory.confidence = current_confidence;
  memory.valid = 1U;

  if (BiasMemory_Save(&memory) == 0)
  {
    printf("BIAS_MEM save bias=%.4f,%.4f conf=%.3f temp=%.2f\r\n",
           memory.bias_x,
           memory.bias_y,
           memory.confidence,
           memory.temperature_degC);
  }
}

/**
 * @brief 应用系统默认配置到零漂补偿配置结构
 * @param config 零漂补偿配置输出指针
 * @details 该函数设置系统级策略参数：
 *          - 启用温度漂移前馈补偿框架
 *          - 设置温度参考点为25°C
 *          - 温度系数初始设为0(中性值)
 * @note 底层算法参数(如滤波系数、学习率)保留在doubleIntegral模块的默认值中
 */
static void ZeroDriftConfig_ApplySystemDefaults(ZeroDriftConfig_t *config)
{
  if (config == NULL)
  {
    return;
  }

  /*
   * Keep the active observer parameters in the algorithm module defaults.
   * main.c only overrides system-level policy here: enable temp feedforward
   * framework and leave the coefficients at their current neutral values.
   */
  ZeroDriftComp_SetDefaultConfig(config);
  config->temp_enable = 1U;
  config->temp_ref = ZERO_DRIFT_TEMP_REF_DEGC;
  config->temp_b0 = 0.0f;
  config->temp_b1 = 0.0f;
}

/**
 * @brief 构建单轴零漂补偿画像参数
 * @param profile 画像输出指针
 * @param motion_noise_std 运动噪声标准差，单位deg/s
 * @param static_conf_tau_sec 静止置信度时间常数，单位秒
 * @param startup_result 启动校准结果指针，可为NULL
 * @details 画像是高层物理调参的唯一入口：
 *          - 时间常数(tau)到滤波系数(alpha)的转换
 *          - 噪声画像到静止阈值的自动缩放
 *          - 若有启动校准结果，应用其噪声参数
 */
static void ZeroDriftProfile_BuildAxis(ZeroDriftProfile_t *profile,
                                       float motion_noise_std,
                                       float static_conf_tau_sec,
                                       const GyroStartupCalibResult_t *startup_result)
{
  if (profile == NULL)
  {
    return;
  }

  /*
   * The profile is the only place where high-level physical tuning lives:
   * tau, noise portrait and threshold scaling. The low-level alpha values are
   * derived later by ZeroDriftProfile_Apply().
   */
  ZeroDriftProfile_SetOisPreset(profile, (float)IMU_SAMPLE_DT_SEC);
  ZeroDriftProfile_SetNoisePicture(profile,
                                   ZERO_DRIFT_DEFAULT_GYRO_NOISE_STD,
                                   motion_noise_std);
  profile->static_conf_tau_sec = static_conf_tau_sec;

  /* 若有有效的启动校准结果，将其噪声参数应用到画像 */
  if (startup_result != NULL && startup_result->valid != 0U)
  {
    (void)GyroStartupCalibResult_ApplyToProfile(startup_result, profile);
  }
}

/**
 * @brief 应用系统默认配置到相对角度配置结构
 * @param config 相对角度配置输出指针
 * @details 相对角度模块输出短时变化角：
 *          - angle_x/y: 短窗口变化角，有幅度限制
 *          - angle_pred_x/y: 指向未来的预测角
 *          累计陀螺仪角度保留在传统积分路径上
 */
static void RelativeAngleConfig_ApplySystemDefaults(RelativeAngleConfig_t *config)
{
  if (config == NULL)
  {
    return;
  }

  RelativeAngle_SetDefaultConfig(config);

  /*
   * Keep relativeAngle as the short-window change-angle output.
   * The cumulative gyro angle remains on the legacy integration path.
   */
  config->angle_limit_x = RELATIVE_ANGLE_LIMIT_DEG;
  config->angle_limit_y = RELATIVE_ANGLE_LIMIT_DEG;
  config->return_tau_sec = RELATIVE_ANGLE_RETURN_TAU_SEC;
  config->predict_time_sec = RELATIVE_ANGLE_PREDICT_SEC;
}

/**
 * @brief 解析固定零偏来源
 * @param memory 零偏存储指针
 * @param memory_fixed_bias 存储中的零偏值
 * @param startup_result 启动校准结果指针
 * @param manual_fixed_bias 手动零偏值
 * @return 零偏来源选择结果
 * @details 零偏来源优先级：
 *          1. 存储器中的有效零偏(最高优先级)
 *          2. 启动校准结果(中等优先级)
 *          3. 手动配置值(最低优先级)
 */
static BiasSourceSelection_t ResolveFixedBiasSource(const BiasMemory_t *memory,
                                                    float memory_fixed_bias,
                                                    const GyroStartupCalibResult_t *startup_result,
                                                    float manual_fixed_bias)
{
  BiasSourceSelection_t selection = {
      .fixed_bias = manual_fixed_bias,
      .source = "manual"};

  /* 优先使用存储器中的有效零偏 */
  if (memory != NULL && memory->valid != 0U)
  {
    selection.fixed_bias = memory_fixed_bias;
    selection.source = "memory";
  }
  /* 其次使用启动校准结果 */
  else if (startup_result != NULL && startup_result->valid != 0U)
  {
    selection.fixed_bias = startup_result->bias_mean;
    selection.source = "startup";
  }

  return selection;
}

/**
 * @brief 处理单帧IMU采样数据
 * @param imu_instance IMU实例指针
 * @param imu_reg_seq 寄存器配置序列
 * @param reg_seq_len 配置序列长度
 * @param gyro_data 原始数据输出指针
 * @param gyro_a_data 物理量数据输出指针
 * @param dt 采样周期
 * @retval 0成功，-1失败
 * @details 该函数是IMU数据处理的主流程：
 *          1. 读取IMU原始数据(加速度+陀螺仪+温度)
 *          2. 转换为物理量单位
 *          3. 执行零漂补偿(调用ZeroDriftComp_UpdateEx)
 *          4. 可能保存零偏到存储器
 *          5. 计算累计角度(梯形积分)
 *          6. 计算相对变化角和预测角
 *          7. 输出调试信息到串口
 */
static int8_t ProcessImuSample(const IMU_Instance_t *imu_instance,
                               const IMU_RegCfg *imu_reg_seq,
                               uint16_t reg_seq_len,
                               IMU_DData_t *gyro_data,
                               IMU_AData_t *gyro_a_data,
                               double dt)
{
  float imu_temp_c;
  IMU_StatusTypeDef imu_status;

  /* 参数检查 */
  if (imu_instance == NULL || imu_reg_seq == NULL || gyro_data == NULL || gyro_a_data == NULL)
  {
    return -1;
  }

  /* 读取IMU原始数据 */
  imu_status = imu_instance->IMU_Get_GyroAccData(imu_instance,
                                                 imu_reg_seq,
                                                 reg_seq_len,
                                                 gyro_data);
  if (imu_status != IMU_OK)
  {
    /* 通信失败，点亮红灯指示错误 */
    imu_error_count++;
    BSP_LED_On(LED_RED);
    return -1;
  }

  /* 通信成功，熄灭红灯 */
  BSP_LED_Off(LED_RED);

  /* 将原始ADC值转换为物理量 */
  imu_instance->IMU_EX_AccGyroData(imu_instance, gyro_data, gyro_a_data);

  /* 获取温度值用于零漂补偿 */
  imu_temp_c = MPU6050_TempRawToDegC(gyro_data->out_data.temp);

  /* X轴零漂补偿 */
  gyro_a_data->gyro_x = ZeroDriftComp_UpdateEx(&zero_drift_comp[0],
                                               gyro_a_data->gyro_x,
                                               imu_temp_c,
                                               (float)dt);
  /* Y轴零漂补偿 */
  gyro_a_data->gyro_y = ZeroDriftComp_UpdateEx(&zero_drift_comp[1],
                                               gyro_a_data->gyro_y,
                                               imu_temp_c,
                                               (float)dt);

  /* 可能保存零偏到存储器 */
  BiasMemory_MaybeSave(imu_temp_c);

  /* 累计角度计算(梯形积分) */
  IMU_Calculate_Angle_From_Gyro(gyro_a_data, dt);

  /* 相对角度计算(泄漏积分) */
  (void)RelativeAngle_Update(&relative_angle,
                             (float)gyro_a_data->gyro_x,
                             (float)gyro_a_data->gyro_y,
                             (float)dt);
  (void)RelativeAngle_GetOutput(&relative_angle, &relative_angle_output);

#if ENABLE_RELATIVE_ANGLE_DEBUG_SUMMARY
  /* 调试统计输出(条件编译) */
  RelativeAngleDebug_Update(&relative_angle_debug,
                            &relative_angle,
                            zero_drift_comp[0].final_gyro,
                            zero_drift_comp[1].final_gyro);
#endif

  /* 输出数据到串口：累计角X, 累计角Y, 相对角X, 相对角Y */
  printf("%.4f,%.4f,%.4f,%.4f\r\n",
         gyro_a_data->GyroAngleX,
         gyro_a_data->GyroAngleY,
         relative_angle_output.angle_x,
         relative_angle_output.angle_y);

  return 0;
}

#if ENABLE_RELATIVE_ANGLE_DEBUG_SUMMARY
static void RelativeAngleDebug_Update(RelativeAngleDebugWindow_t *window,
                                      const RelativeAngleState_t *state,
                                      float gyro_x_deg_s,
                                      float gyro_y_deg_s)
{
  float avg_gyro_x;
  float avg_gyro_y;
  float avg_angle_x;
  float avg_angle_y;
  float avg_angle_pred_x;
  float avg_angle_pred_y;

  if (window == NULL || state == NULL || state->is_init == 0U)
  {
    return;
  }

  window->sample_count++;
  window->sum_gyro_x += gyro_x_deg_s;
  window->sum_gyro_y += gyro_y_deg_s;
  window->sum_angle_x += state->output.angle_x;
  window->sum_angle_y += state->output.angle_y;
  window->sum_angle_pred_x += state->output.angle_pred_x;
  window->sum_angle_pred_y += state->output.angle_pred_y;

  if (window->sample_count < ANGLE_DEBUG_WINDOW_SAMPLES)
  {
    return;
  }

  avg_gyro_x = window->sum_gyro_x / (float)window->sample_count;
  avg_gyro_y = window->sum_gyro_y / (float)window->sample_count;
  avg_angle_x = window->sum_angle_x / (float)window->sample_count;
  avg_angle_y = window->sum_angle_y / (float)window->sample_count;
  avg_angle_pred_x = window->sum_angle_pred_x / (float)window->sample_count;
  avg_angle_pred_y = window->sum_angle_pred_y / (float)window->sample_count;

  printf("DBG angle_avg_1s gyro_x=%.5f gyro_y=%.5f angle_x=%.3f angle_y=%.3f pred_x=%.3f pred_y=%.3f\r\n",
         avg_gyro_x,
         avg_gyro_y,
         avg_angle_x,
         avg_angle_y,
         avg_angle_pred_x,
         avg_angle_pred_y);

  memset(window, 0, sizeof(*window));
}
#endif

static int8_t RunGyroStartupCalibration(const IMU_Instance_t *imu_instance,
                                        const IMU_RegCfg *imu_reg_seq,
                                        uint16_t reg_seq_len,
                                        GyroStartupCalibResult_t *result_x,
                                        GyroStartupCalibResult_t *result_y)
{
  GyroStartupCalibConfig_t calib_cfg_x = {0};
  GyroStartupCalibConfig_t calib_cfg_y = {0};
  GyroStartupCalib_t calib_x = {0};
  GyroStartupCalib_t calib_y = {0};
  IMU_DData_t gyro_data = {0};
  IMU_AData_t gyro_a_data = {0};
  uint32_t attempt = 0U;
  uint32_t accepted_samples = 0U;
  uint32_t motion_reset_count = 0U;

  if (imu_instance == NULL || imu_reg_seq == NULL || result_x == NULL || result_y == NULL)
  {
    return -1;
  }

  memset(result_x, 0, sizeof(*result_x));
  memset(result_y, 0, sizeof(*result_y));

  GyroStartupCalib_SetDefaultConfig(&calib_cfg_x);
  GyroStartupCalib_SetDefaultConfig(&calib_cfg_y);
  calib_cfg_x.sample_target = GYRO_STARTUP_CALIB_SAMPLE_TARGET;
  calib_cfg_y.sample_target = GYRO_STARTUP_CALIB_SAMPLE_TARGET;

  if (GyroStartupCalib_Init(&calib_x, &calib_cfg_x) != 0 ||
      GyroStartupCalib_Init(&calib_y, &calib_cfg_y) != 0)
  {
    return -1;
  }

  IMU_AData_Init(&gyro_a_data);

  printf("CAL start: keep device still, target_samples=%lu max_attempts=%lu\r\n",
         (unsigned long)GYRO_STARTUP_CALIB_SAMPLE_TARGET,
         (unsigned long)GYRO_STARTUP_CALIB_MAX_ATTEMPTS);

  while (attempt < GYRO_STARTUP_CALIB_MAX_ATTEMPTS)
  {
    int8_t push_res_x;
    int8_t push_res_y;
    IMU_StatusTypeDef imu_status = imu_instance->IMU_Get_GyroAccData(imu_instance,
                                                                     imu_reg_seq,
                                                                     reg_seq_len,
                                                                     &gyro_data);
    if (imu_status != IMU_OK)
    {
      imu_error_count++;
      BSP_LED_On(LED_RED);
      HAL_Delay((uint32_t)(IMU_SAMPLE_DT_SEC * 1000.0));
      attempt++;
      continue;
    }

    BSP_LED_Off(LED_RED);
    imu_instance->IMU_EX_AccGyroData(imu_instance, &gyro_data, &gyro_a_data);

    push_res_x = GyroStartupCalib_PushSample(&calib_x, (float)gyro_a_data.gyro_x);
    push_res_y = GyroStartupCalib_PushSample(&calib_y, (float)gyro_a_data.gyro_y);

    if (push_res_x == 1 || push_res_y == 1)
    {
      motion_reset_count++;
    }
    else if (push_res_x == 0 && push_res_y == 0)
    {
      accepted_samples++;
    }

    if (GyroStartupCalib_IsReady(&calib_x) != 0U &&
        GyroStartupCalib_IsReady(&calib_y) != 0U)
    {
      break;
    }

    HAL_Delay((uint32_t)(IMU_SAMPLE_DT_SEC * 1000.0));
    attempt++;
  }

  (void)GyroStartupCalib_GetResult(&calib_x, result_x);
  (void)GyroStartupCalib_GetResult(&calib_y, result_y);

  printf("CAL done: valid=%u,%u bias=%.4f,%.4f samples=%lu resets=%lu\r\n",
         result_x->valid,
         result_y->valid,
         result_x->bias_mean,
         result_y->bias_mean,
         (unsigned long)accepted_samples,
         (unsigned long)motion_reset_count);
  printf("CAL noise: gyro_std=%.5f,%.5f motion_std=%.5f,%.5f\r\n",
         result_x->gyro_noise_std,
         result_y->gyro_noise_std,
         result_x->motion_noise_std,
         result_y->motion_noise_std);

  return ((result_x->valid != 0U) && (result_y->valid != 0U)) ? 0 : -1;
}

/**
 * @brief 初始化零漂补偿系统
 * @param startup_result_x X轴启动校准结果指针，可为NULL
 * @param startup_result_y Y轴启动校准结果指针，可为NULL
 * @retval None
 * @details 该函数完成以下初始化工作:
 *          1. 设置零漂补偿画像参数(时间常数、噪声参数、阈值系数)
 *          2. 配置零偏观测器参数(学习率、变化率限制)
 *          3. 启用温度漂移前馈补偿框架
 *          4. 应用启动校准结果到画像参数
 *          5. 初始化变化角计算模块
 *
 * @note 画像参数使用物理语义明确的时间常数，底层alpha系数由
 *       ZeroDriftProfile_Apply()自动换算，保证采样率变化后行为一致
 */
static void ZeroDriftComp_InitSystem(const GyroStartupCalibResult_t *startup_result_x,
                                     const GyroStartupCalibResult_t *startup_result_y)
{
  BiasMemory_t bias_memory = {0};
  ZeroDriftConfig_t zero_drift_config_x = {0};
  ZeroDriftConfig_t zero_drift_config_y = {0};
  ZeroDriftProfile_t zero_drift_profile_x = {0};
  ZeroDriftProfile_t zero_drift_profile_y = {0};
  RelativeAngleConfig_t relative_angle_config = {0};
  BiasSourceSelection_t bias_source_x;
  BiasSourceSelection_t bias_source_y;
  int8_t status_x;
  int8_t status_y;

  ZeroDriftConfig_ApplySystemDefaults(&zero_drift_config_x);
  ZeroDriftConfig_ApplySystemDefaults(&zero_drift_config_y);

  ZeroDriftProfile_BuildAxis(&zero_drift_profile_x,
                             ZERO_DRIFT_DEFAULT_MOTION_NOISE_STD_X,
                             ZERO_DRIFT_STATIC_CONF_TAU_X_SEC,
                             startup_result_x);
  ZeroDriftProfile_BuildAxis(&zero_drift_profile_y,
                             ZERO_DRIFT_DEFAULT_MOTION_NOISE_STD_Y,
                             ZERO_DRIFT_STATIC_CONF_TAU_Y_SEC,
                             startup_result_y);

  (void)ZeroDriftProfile_Apply(&zero_drift_config_x, &zero_drift_profile_x);
  (void)ZeroDriftProfile_Apply(&zero_drift_config_y, &zero_drift_profile_y);

  RelativeAngleConfig_ApplySystemDefaults(&relative_angle_config);

  (void)BiasMemory_Load(&bias_memory);
  bias_source_x = ResolveFixedBiasSource(&bias_memory,
                                         bias_memory.bias_x,
                                         startup_result_x,
                                         MANUAL_FIXED_BIAS_X);
  bias_source_y = ResolveFixedBiasSource(&bias_memory,
                                         bias_memory.bias_y,
                                         startup_result_y,
                                         MANUAL_FIXED_BIAS_Y);

  status_x = ZeroDriftComp_Init(&zero_drift_comp[0], &zero_drift_config_x, bias_source_x.fixed_bias);
  status_y = ZeroDriftComp_Init(&zero_drift_comp[1], &zero_drift_config_y, bias_source_y.fixed_bias);

  if (status_x != 0)
  {
    printf("SYS zero_drift_init_failed axis=X\r\n");
  }
  if (status_y != 0)
  {
    printf("SYS zero_drift_init_failed axis=Y\r\n");
  }

  BiasMemoryMonitor_Reset(&bias_memory_monitor);

  printf("SYS bias source=%s,%s value=%.4f,%.4f mem_valid=%u mem_conf=%.3f\r\n",
         bias_source_x.source,
         bias_source_y.source,
         bias_source_x.fixed_bias,
         bias_source_y.fixed_bias,
         bias_memory.valid,
         bias_memory.confidence);

  if (RelativeAngle_Init(&relative_angle, &relative_angle_config) != 0)
  {
    printf("SYS relative_angle_init_failed\r\n");
  }

  printf("SYS ready\r\n");
}

/* USER CODE END 0 */

/**
 * @brief  The application entry point.
 * @retval int
 */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_I2C2_Init();
  MX_USART2_UART_Init();
  MX_ICACHE_Init();
  MX_TIM12_Init();
  /* USER CODE BEGIN 2 */
  /* Initialize leds before any error path may use them. */
  BSP_LED_Init(LED_GREEN);
  BSP_LED_Init(LED_YELLOW);
  BSP_LED_Init(LED_RED);

  /* 等待 MPU6050 上电稳定，避免刚上电时 I2C 无响应 */
  HAL_Delay(100);

  /* 扫描 I2C 总线，确认 MPU6050 是否应答 */
  uint8_t found_device = 0;
  for (uint8_t addr = 0x68; addr <= 0x69; addr++)
  {
    if (HAL_I2C_IsDeviceReady(&hi2c2, addr << 1, 3, 100) == HAL_OK)
    {
      found_device = 1;
    }
  }
  if (!found_device)
  {
    printf("SYS i2c_device_not_found expected=0x68_or_0x69\r\n");
  }

  const IMU_RegCfg *MPU6050_InitSeq;
  uint16_t mpu6050_seqcnt;

  IMU_DData_t GyroData = {0};
  IMU_AData_t GyroAData = {0};
  IMU_EX_Function_t EX_Function = {
      .IMU_EX_Write_OneByte = NULL,
      .IMU_EX_Read_OneByte = NULL,
      .u8_ex_u16 = u8_ex_u16_default,
      .IMU_EX_WriteBit = IMU_RegSetBit,
      .Delay_us = delay_us_Defalut};

  IMU_Info_t MPU6050_Info = {
      .ACC_ADC_Bit = 16,
      .GYRO_ADC_Bit = 16,
      .acc_scale_max = 2,
      .gyro_scale_max = 500,
      .enableINT = 0,
      .IMU_name = "MPU6050",
      .slaveid_8bit = devAddr,
      .useFIFO = 0};

  IMU_Instance_t MPU6050_Instance =
      {
          .IMU_info = &MPU6050_Info,
          .IMU_transport_pointer = &hi2c2,
          .imu_trans_mode = TRANSFER_MODE_POLLING,
          .imu_CommInterface = COMM_INTERFACE_HWI2C,
          .IMU_Get_RegCfg = MPU6050_GetInitConfig,
          .imu_ex_funtions = &EX_Function,
      };

  IMU_AData_Init(&GyroAData);
  BiasMemory_Init();
  double dt = IMU_SAMPLE_DT_SEC;

  IMU_StatusTypeDef Init_Handle_Res;
  GyroStartupCalibResult_t startup_result_x = {0};
  GyroStartupCalibResult_t startup_result_y = {0};
  do
  {
    Init_Handle_Res = IMU_Init_DefaultFunction(&MPU6050_Instance);
  } while (Init_Handle_Res == IMU_ERROR);

  MPU6050_Instance.IMU_Get_RegCfg(&MPU6050_InitSeq, &mpu6050_seqcnt);

  IMU_StatusTypeDef cfg_status = MPU6050_Instance.IMU_Init_IMUCfg(&MPU6050_Instance, MPU6050_InitSeq, mpu6050_seqcnt);
  if (cfg_status != IMU_OK)
  {
    printf("SYS imu_config_failed enter_error_state=1\r\n");
    BSP_LED_On(LED_RED);
    while (1)
    {
      HAL_Delay(500);
      BSP_LED_Toggle(LED_RED);
    }
  }
  MPU6050_Instance.IMU_EX_GetCfgFun(&MPU6050_Instance, &MPU6050_InitSeq, &mpu6050_seqcnt, MPU6050_GetGyroAccConfig);

#if USE_GYRO_STARTUP_CALIB
  if (RunGyroStartupCalibration(&MPU6050_Instance,
                                MPU6050_InitSeq,
                                mpu6050_seqcnt,
                                &startup_result_x,
                                &startup_result_y) != 0)
  {
    printf("CAL fallback=1\r\n");
  }
#else
  printf("CAL disabled: using manual bias %.4f,%.4f\r\n",
         (double)MANUAL_FIXED_BIAS_X,
         (double)MANUAL_FIXED_BIAS_Y);
#endif

  /* 初始化零漂补偿 */
  ZeroDriftComp_InitSystem(&startup_result_x, &startup_result_y);

  /* 启动定时器中断，按 100Hz 触发采样 */
  HAL_TIM_Base_Start_IT(&htim12);

  memset(&GyroData, 0, sizeof(GyroData));
  /* USER CODE END 2 */

  /* Initialize USER push-button, will be used to trigger an interrupt each time it's pressed.*/
  BSP_PB_Init(BUTTON_USER, BUTTON_MODE_EXTI);

  /* Initialize COM1 port (115200, 8 bits (7-bit data + 1 stop bit), no parity */
  BspCOMInit.BaudRate = 115200;
  BspCOMInit.WordLength = COM_WORDLENGTH_8B;
  BspCOMInit.StopBits = COM_STOPBITS_1;
  BspCOMInit.Parity = COM_PARITY_NONE;
  BspCOMInit.HwFlowCtl = COM_HWCONTROL_NONE;
  if (BSP_COM_Init(COM1, &BspCOMInit) != BSP_ERROR_NONE)
  {
    Error_Handler();
  }

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    if (GetSampleFlag())
    {
      ClearSampleFlag();
      (void)ProcessImuSample(&MPU6050_Instance,
                             MPU6050_InitSeq,
                             mpu6050_seqcnt,
                             &GyroData,
                             &GyroAData,
                             dt);

      /* USER CODE END WHILE */

      /* USER CODE BEGIN 3 */
    }
    /* USER CODE END 3 */
  }

  /* USER CODE END 4 */
}

/**
 * @brief System Clock Configuration
 * @retval None
 */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
   */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE0);

  while (!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY))
  {
  }

  /** Initializes the RCC Oscillators according to the specified parameters
   * in the RCC_OscInitTypeDef structure.
   */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLL1_SOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 250;
  RCC_OscInitStruct.PLL.PLLP = 2;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  RCC_OscInitStruct.PLL.PLLR = 2;
  RCC_OscInitStruct.PLL.PLLRGE = RCC_PLL1_VCIRANGE_1;
  RCC_OscInitStruct.PLL.PLLVCOSEL = RCC_PLL1_VCORANGE_WIDE;
  RCC_OscInitStruct.PLL.PLLFRACN = 0;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
   */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2 | RCC_CLOCKTYPE_PCLK3;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure the programming delay
   */
  __HAL_FLASH_SET_PROGRAM_DELAY(FLASH_PROGRAMMING_DELAY_2);
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
 * @brief  This function is executed in case of error occurrence.
 * @retval None
 */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
 * @brief  Reports the name of the source file and the source line number
 *         where the assert_param error has occurred.
 * @param  file: pointer to the source file name
 * @param  line: assert_param error line source number
 * @retval None
 */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
