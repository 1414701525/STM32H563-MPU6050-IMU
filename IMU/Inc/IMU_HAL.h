/**
 * @file IMU_HAL.h
 * @brief IMU硬件抽象层头文件
 * @details 该文件定义了IMU(惯性测量单元)的硬件抽象层接口，
 *          提供与具体传感器型号无关的通用操作框架。
 *
 * 主要功能：
 * - 定义IMU实例结构和通信接口
 * - 提供寄存器读写、数据转换的标准接口
 * - 实现卡尔曼滤波器进行姿态融合
 * - 提供零偏估计和补偿算法
 *
 * 支持的通信接口：
 * - 硬件I2C (HWI2C)
 * - 软件I2C (SoftI2C)
 * - 硬件SPI (HWSPI)
 */

#ifndef __IMU_HAL_H__
#define __IMU_HAL_H__

#include <stdint.h>
#include "IMU_struct.h"

#ifdef __cplusplus
extern "C"
{
#endif

/*============================================================================*/
/*                        宏定义                                               */
/*============================================================================*/

/** @brief 加速度X轴标识字符串 */
#define IMU_ACCX_DEF "accx"
/** @brief 加速度Y轴标识字符串 */
#define IMU_ACCY_DEF "accy"
/** @brief 加速度Z轴标识字符串 */
#define IMU_ACCZ_DEF "accz"

/** @brief 陀螺仪X轴标识字符串 */
#define IMU_GYROX_DEF "gyrox"
/** @brief 陀螺仪Y轴标识字符串 */
#define IMU_GYROY_DEF "gyroy"
/** @brief 陀螺仪Z轴标识字符串 */
#define IMU_GYROZ_DEF "gyroz"

    /*============================================================================*/
    /*                        类型定义                                             */
    /*============================================================================*/

    /** @brief IMU实例前向声明 */
    typedef struct IMU_Instance_t IMU_Instance_t;

    /**
     * @brief IMU数据传输模式枚举
     */
    typedef enum
    {
        TRANSFER_MODE_POLLING,   /* 轮询模式：CPU阻塞等待传输完成 */
        TRANSFER_MODE_INTERRUPT, /* 中断模式：传输完成后触发中断 */
        TRANSFER_MODE_DMA,       /* DMA模式：由DMA控制器完成数据传输 */
        TRANSFER_MODE_UNKNOWN    /* 未知模式 */
    } IMU_TransMode;

    /**
     * @brief IMU扩展功能函数指针结构体
     * @details 提供平台相关的扩展功能，如软件I2C、位操作、延时等
     */
    typedef struct IMU_EX_Function_t
    {
        /** @brief 写单字节函数指针(用于软件I2C) */
        void (*IMU_EX_Write_OneByte)(uint16_t slave_id, uint8_t reg, uint8_t *Pdata, uint16_t data_len);
        /** @brief 读单字节函数指针(用于软件I2C) */
        void (*IMU_EX_Read_OneByte)(uint16_t slave_id, uint8_t reg, uint8_t *Pdata, uint16_t data_len);
        /** @brief 字节合并函数指针(将两个uint8_t合并为uint16_t) */
        void (*u8_ex_u16)(const uint8_t *Pdata, uint16_t *out_u16data, const IMU_Reg_EndianType EndianType);
        /** @brief 寄存器位操作函数指针 */
        void (*IMU_EX_WriteBit)(const IMU_Instance_t *imu_instance, uint8_t RegAddr, uint8_t BitStart, uint8_t Length, uint8_t Data);
        /** @brief 微秒级延时函数指针 */
        void (*Delay_us)(int us);
    } IMU_EX_Function_t;

    /**
     * @brief IMU实例结构体
     * @details 封装IMU的所有信息、配置和操作函数指针，
     *          实现面向对象的硬件抽象层设计
     */
    typedef struct IMU_Instance_t
    {
        /** @brief 通信接口类型(I2C/SPI) */
        IMU_CommInterface imu_CommInterface;
        /** @brief 数据传输模式(轮询/中断/DMA) */
        IMU_TransMode imu_trans_mode;
        /** @brief 传输层指针(I2C句柄或SPI句柄) */
        void *IMU_transport_pointer;

        /** @brief IMU基本信息指针(名称、量程等) */
        IMU_Info_t *IMU_info;

        /** @brief 扩展功能函数指针 */
        IMU_EX_Function_t *imu_ex_funtions;

        /** @brief 获取寄存器配置序列函数指针 */
        IMU_StatusTypeDef (*IMU_Get_RegCfg)(const IMU_RegCfg **config_out, uint16_t *cnt);

        /** @brief 执行寄存器配置序列函数指针 */
        IMU_StatusTypeDef (*IMU_Init_IMUCfg)(const IMU_Instance_t *imu_instance, const IMU_RegCfg *imu_config, uint16_t cnt);

        /** @brief 原始数据转物理量函数指针 */
        IMU_StatusTypeDef (*IMU_EX_AccGyroData)(const IMU_Instance_t *imu_instance, const IMU_DData_t *orin_imu_data, IMU_AData_t *out_imu_data);

        /** @brief 写寄存器函数指针 */
        IMU_StatusTypeDef (*IMU_Write)(const IMU_Instance_t *imu_instance, uint8_t reg, uint8_t *pdata, uint16_t data_len);

        /** @brief 读寄存器函数指针 */
        IMU_StatusTypeDef (*IMU_Read)(const IMU_Instance_t *imu_instance, uint8_t reg, uint8_t *pdata, uint16_t data_len);

        /** @brief 获取陀螺仪和加速度数据函数指针 */
        IMU_StatusTypeDef (*IMU_Get_GyroAccData)(const IMU_Instance_t *imu_instance, const IMU_RegCfg *IMU_Reg_Seq, uint16_t RegCfgSeq_Len, IMU_DData_t *out_imu_data);

        /** @brief 切换配置序列函数指针 */
        IMU_StatusTypeDef (*IMU_EX_GetCfgFun)(IMU_Instance_t *imu_instance, const IMU_RegCfg **in_outseq, uint16_t *seq_len, IMU_StatusTypeDef (*GetCfgFun)(const IMU_RegCfg **config_out, uint16_t *cnt));

    } IMU_Instance_t;

    /*============================================================================*/
    /*                        基础操作函数声明                                     */
    /*============================================================================*/

    /**
     * @brief 将两个uint8_t合并为uint16_t
     * @param Pdata 输入数据指针(指向两个字节)
     * @param out_u16data 输出数据指针
     * @param EndianType 字节序类型(大端/小端)
     */
    void u8_ex_u16_default(const uint8_t *Pdata, uint16_t *out_u16data, const IMU_Reg_EndianType EndianType);

    /**
     * @brief 设置寄存器的指定位域
     * @param imu_instance IMU实例指针
     * @param RegAddr 寄存器地址
     * @param BitStart 起始位位置(0-7)
     * @param Length 位域长度
     * @param Data 要写入的数据
     */
    void IMU_RegSetBit(const IMU_Instance_t *imu_instance, uint8_t RegAddr, uint8_t BitStart, uint8_t Length, uint8_t Data);

    /**
     * @brief 微秒级延时函数(基于SysTick)
     * @param us 延时时间，单位微秒
     * @note 实际精度为毫秒级，向上取整
     */
    void delay_us_Defalut(int us);

    /**
     * @brief 默认读寄存器函数
     * @param imu_instance IMU实例指针
     * @param reg 寄存器地址
     * @param pdata 数据缓冲区指针
     * @param data_len 数据长度
     * @retval IMU_OK成功，IMU_ERROR失败
     */
    IMU_StatusTypeDef IMU_Read_Default(const IMU_Instance_t *imu_instance, uint8_t reg, uint8_t *pdata, uint16_t data_len);

    /**
     * @brief 默认写寄存器函数
     * @param imu_instance IMU实例指针
     * @param reg 寄存器地址
     * @param pdata 数据指针
     * @param data_len 数据长度
     * @retval IMU_OK成功，IMU_ERROR失败
     */
    IMU_StatusTypeDef IMU_Write_Default(const IMU_Instance_t *imu_instance, uint8_t reg, uint8_t *pdata, uint16_t data_len);

    /**
     * @brief 默认数据转换函数(原始ADC值转物理量)
     * @param imu_instance IMU实例指针
     * @param orin_imu_data 原始数据指针
     * @param out_imu_data 输出物理量数据指针
     * @retval IMU_OK成功，IMU_ERROR失败
     */
    IMU_StatusTypeDef IMU_EX_AccGyroData_Default(const IMU_Instance_t *imu_instance, const IMU_DData_t *orin_imu_data, IMU_AData_t *out_imu_data);

    /**
     * @brief 初始化IMU实例的默认函数指针
     * @param imu_instance IMU实例指针
     * @retval IMU_OK成功，IMU_ERROR失败
     */
    IMU_StatusTypeDef IMU_Init_DefaultFunction(IMU_Instance_t *imu_instance);

    /**
     * @brief 默认获取陀螺仪和加速度数据函数
     * @param imu_instance IMU实例指针
     * @param IMU_Reg_Seq 寄存器配置序列
     * @param RegCfgSeq_Len 序列长度
     * @param out_imu_data 输出数据指针
     * @retval IMU_OK成功，IMU_ERROR失败
     */
    IMU_StatusTypeDef IMU_Get_GyroAccData_Default(const IMU_Instance_t *imu_instance, const IMU_RegCfg *IMU_Reg_Seq, uint16_t RegCfgSeq_Len, IMU_DData_t *out_imu_data);

    /**
     * @brief 默认切换配置序列函数
     * @param imu_instance IMU实例指针
     * @param in_outseq 配置序列输出指针
     * @param seq_len 序列长度输出指针
     * @param GetCfgFun 获取配置函数指针
     * @retval IMU_OK成功
     */
    IMU_StatusTypeDef IMU_EX_GetCfgFun_Default(IMU_Instance_t *imu_instance, const IMU_RegCfg **in_outseq, uint16_t *seq_len, IMU_StatusTypeDef (*GetCfgFun)(const IMU_RegCfg **config_out, uint16_t *cnt));

    /*============================================================================*/
    /*                        卡尔曼滤波器函数声明                                 */
    /*============================================================================*/

    /**
     * @brief 初始化卡尔曼滤波器
     * @param Kalman 卡尔曼结构体指针
     * @param Q_angle 角度过程噪声协方差
     * @param Q_bias 零偏过程噪声协方差
     * @param R_measure 测量噪声协方差
     */
    void Kalman_Init(Kalman_t *Kalman, double Q_angle, double Q_bias, double R_measure);

    /**
     * @brief 卡尔曼滤波器更新，融合加速度计角度和陀螺仪角速度
     * @param Kalman 卡尔曼结构体指针
     * @param newAngle 加速度计计算的角度，单位度
     * @param newRate 陀螺仪角速度，单位deg/s
     * @param dt 采样周期，单位秒
     * @retval 滤波后的角度，单位度
     */
    double Kalman_getAngle(Kalman_t *Kalman, double newAngle, double newRate, double dt);

    /*============================================================================*/
    /*                        姿态角计算函数声明                                   */
    /*============================================================================*/

    /**
     * @brief 计算姿态角，融合加速度计和陀螺仪数据
     * @param imu_instance IMU实例指针
     * @param gyro_data 原始数据指针
     * @param angle_data 姿态数据指针
     * @param dt 采样周期
     * @param KalmanX X轴卡尔曼滤波器指针
     * @param KalmanY Y轴卡尔曼滤波器指针
     */
    void IMU_Calculate_Angle(const IMU_Instance_t *imu_instance, IMU_DData_t *gyro_data, IMU_AData_t *angle_data, double dt, Kalman_t *KalmanX, Kalman_t *KalmanY);

    /**
     * @brief 从陀螺仪角速度积分计算角度(梯形积分)
     * @param angle_data 姿态数据指针
     * @param dt 采样周期
     */
    void IMU_Calculate_Angle_From_Gyro(IMU_AData_t *angle_data, double dt);

    /**
     * @brief 单轴角度积分计算(静态函数版本)
     * @param gyro_x 陀螺仪角速度
     * @param dt 采样周期
     * @retval 积分后的角度
     */
    double IMU_Angle_single(double gyro_x, double dt);

    /*============================================================================*/
    /*                        低通滤波器零偏估计函数声明                           */
    /*============================================================================*/

    /**
     * @brief 初始化低通滤波器零偏估计模块
     * @param lpf 低通滤波器结构体指针
     * @param cutoff_freq 截止频率，单位Hz
     * @param sample_freq 采样频率，单位Hz
     */
    void LPF_Bias_Init(LPF_Bias_t *lpf, double cutoff_freq, double sample_freq);

    /**
     * @brief 更新低通滤波器零偏估计
     * @param lpf 低通滤波器结构体指针
     * @param gyro_x X轴角速度
     * @param gyro_y Y轴角速度
     * @param gyro_z Z轴角速度
     * @note 根据角速度模值自适应调整滤波系数
     */
    void LPF_Bias_Update(LPF_Bias_t *lpf, double gyro_x, double gyro_y, double gyro_z);

    /*============================================================================*/
    /*                        高通滤波器零偏估计函数声明                           */
    /*============================================================================*/

    /**
     * @brief 初始化高通滤波器零偏估计模块
     * @param hpf 高通滤波器结构体指针
     * @param cutoff_freq 截止频率，单位Hz
     * @param sample_freq 采样频率，单位Hz
     */
    void HPF_Bias_Init(HPF_Bias_t *hpf, double cutoff_freq, double sample_freq);

    /**
     * @brief 更新高通滤波器零偏估计
     * @param hpf 高通滤波器结构体指针
     * @param input 输入信号
     * @retval 估计的零偏
     */
    double HPF_Bias_Update(HPF_Bias_t *hpf, double input);

    /**
     * @brief 重置高通滤波器状态
     * @param hpf 高通滤波器结构体指针
     */
    void HPF_Bias_Reset(HPF_Bias_t *hpf);

    /**
     * @brief 使用高通滤波器补偿零偏
     * @param hpf 高通滤波器结构体指针
     * @param input 输入信号
     * @retval 估计的零偏
     */
    double IMU_Compensate_Bias_HPF(HPF_Bias_t *hpf, double input);

    /*============================================================================*/
    /*                        PI控制器函数声明                                     */
    /*============================================================================*/

    /**
     * @brief 初始化PI控制器
     * @param pi PI控制器结构体指针
     * @param Kp 比例系数
     * @param Ki 积分系数
     * @param max_integral 积分限幅
     */
    void PI_Controller_Init(PI_Controller_t *pi, double Kp, double Ki, double max_integral);

    /**
     * @brief 更新PI控制器
     * @param pi PI控制器结构体指针
     * @param gyro_x X轴角速度
     * @param gyro_y Y轴角速度
     * @param gyro_z Z轴角速度
     * @param reference 参考值(通常为0)
     */
    void PI_Controller_Update(PI_Controller_t *pi, double gyro_x, double gyro_y, double gyro_z, double reference);

    /**
     * @brief 重置PI控制器状态
     * @param pi PI控制器结构体指针
     */
    void PI_Controller_Reset(PI_Controller_t *pi);

    /*============================================================================*/
    /*                        其他辅助函数声明                                     */
    /*============================================================================*/

    /**
     * @brief 初始化姿态数据结构体
     * @param data 姿态数据指针
     */
    void IMU_AData_Init(IMU_AData_t *data);

    /**
     * @brief 静态校准陀螺仪零偏
     * @param imu_instance IMU实例指针
     * @param IMU_Reg_Seq 寄存器配置序列
     * @param RegSeq_Len 序列长度
     * @param gyro_data 原始数据指针
     * @param lpf 低通滤波器结构体指针
     * @param sample_count 采样次数
     */
    void IMU_Calibrate_Gyro(const IMU_Instance_t *imu_instance, const IMU_RegCfg *IMU_Reg_Seq, uint16_t RegSeq_Len, IMU_DData_t *gyro_data, LPF_Bias_t *lpf, uint16_t sample_count);

    /**
     * @brief 零偏补偿函数
     * @param lpf 低通滤波器结构体指针
     * @param pi PI控制器结构体指针
     * @param angle_data 姿态数据指针
     */
    void IMU_Compensate_Bias(LPF_Bias_t *lpf, PI_Controller_t *pi, IMU_AData_t *angle_data);

    /**
     * @brief 使用加速度计修正陀螺仪积分角度
     * @param angle_data 姿态数据指针
     * @param alpha 混合系数(0-1，越大越信任陀螺仪)
     */
    void IMU_Correct_Gyro_Angle(IMU_AData_t *angle_data, double alpha);

    /**
     * @brief 重置角度数据
     * @param angle_data 姿态数据指针
     */
    void IMU_Reset_Angle(IMU_AData_t *angle_data);

#ifdef __cplusplus
}
#endif

#endif /*__IMU_HAL_H__ */
