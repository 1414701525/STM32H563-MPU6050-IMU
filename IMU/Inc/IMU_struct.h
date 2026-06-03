/**
 * @file IMU_struct.h
 * @brief IMU数据结构定义头文件
 * @details 该文件定义了IMU模块使用的所有数据结构，
 *          包括状态枚举、滤波器结构体、数据结构体等。
 */

#ifndef __IMU_STRUCT_H__
#define __IMU_STRUCT_H__

#include <stdint.h>
#include <stdbool.h>

/* 匿名结构体支持 */
#if defined(__CC_ARM)
#pragma anon_unions
#endif

#ifdef __cplusplus
extern "C"
{
#endif

    /*============================================================================*/
    /*                        状态枚举定义                                         */
    /*============================================================================*/

    /**
     * @brief IMU操作状态枚举
     */
    typedef enum
    {
        IMU_OK = 0x00U,   /* 操作成功 */
        IMU_ERROR = 0x01U /* 操作失败 */
    } IMU_StatusTypeDef;

/*============================================================================*/
/*                        常量宏定义                                           */
/*============================================================================*/

/** @brief 弧度转角度系数：180/π */
#define RAD_TO_DEG 57.295779513082320876798154814105

    /*============================================================================*/
    /*                        卡尔曼滤波器结构体                                   */
    /*============================================================================*/

    /**
     * @brief 卡尔曼滤波器结构体
     * @details 用于融合加速度计和陀螺仪数据，估计真实角度和陀螺仪零偏
     */
    typedef struct
    {
        double angle;     /* 估计的角度，单位度 */
        double bias;      /* 估计的陀螺仪零偏，单位deg/s */
        double P[2][2];   /* 误差协方差矩阵 2x2 */
        double Q_angle;   /* 角度过程噪声协方差 */
        double Q_bias;    /* 零偏过程噪声协方差 */
        double R_measure; /* 测量噪声协方差 */
    } Kalman_t;

    /*============================================================================*/
    /*                        低通滤波器零偏估计结构体                             */
    /*============================================================================*/

    /**
     * @brief 低通滤波器零偏估计结构体
     * @details 使用自适应低通滤波器估计陀螺仪零偏
     */
    typedef struct
    {
        double alpha_x;      /* X轴滤波系数 */
        double alpha_y;      /* Y轴滤波系数 */
        double alpha_z;      /* Z轴滤波系数 */
        double fixed_bias_x; /* X轴固定零偏 */
        double fixed_bias_y; /* Y轴固定零偏 */
        double fixed_bias_z; /* Z轴固定零偏 */
        double bias_x;       /* X轴LPF估计的动态零偏 */
        double bias_y;       /* Y轴LPF估计的动态零偏 */
        double bias_z;       /* Z轴LPF估计的动态零偏 */
    } LPF_Bias_t;

    /*============================================================================*/
    /*                        高通滤波器零偏估计结构体                             */
    /*============================================================================*/

    /**
     * @brief 高通滤波器零偏估计结构体
     * @details 使用高通滤波器分离低频分量作为零偏估计
     */
    typedef struct
    {
        double alpha;           /* 滤波系数 */
        double prev_input;      /* 上一帧输入值 */
        double prev_output;     /* 上一帧输出值 */
        double bias;            /* 估计的零偏 */
        uint8_t is_initialized; /* 初始化标志 */
    } HPF_Bias_t;

    /*============================================================================*/
    /*                        PI控制器结构体                                       */
    /*============================================================================*/

    /**
     * @brief PI控制器结构体
     * @details 用于零偏闭环控制
     */
    typedef struct
    {
        double Kp;                /* 比例系数 */
        double Ki;                /* 积分系数 */
        double integral_x;        /* X轴积分项 */
        double integral_y;        /* Y轴积分项 */
        double integral_z;        /* Z轴积分项 */
        double max_integral;      /* 积分限幅 */
        double bias_correction_x; /* X轴零偏修正输出 */
        double bias_correction_y; /* Y轴零偏修正输出 */
        double bias_correction_z; /* Z轴零偏修正输出 */
    } PI_Controller_t;

    /*============================================================================*/
    /*                        IMU姿态数据结构体                                    */
    /*============================================================================*/

    /**
     * @brief IMU姿态数据结构体
     * @details 存储转换后的物理量数据和计算得到的姿态角
     */
    typedef struct
    {
        double acc_x; /* X轴加速度，单位g */
        double acc_y; /* Y轴加速度，单位g */
        double acc_z; /* Z轴加速度，单位g */

        double gyro_x; /* X轴角速度，单位deg/s */
        double gyro_y; /* Y轴角速度，单位deg/s */
        double gyro_z; /* Z轴角速度，单位deg/s */

        double prev_gyro_x; /* 上一帧X轴角速度(用于梯形积分) */
        double prev_gyro_y; /* 上一帧Y轴角速度 */
        double prev_gyro_z; /* 上一帧Z轴角速度 */

        double roll;  /* 横滚角，单位度 */
        double pitch; /* 俯仰角，单位度 */
        double yaw;   /* 偏航角，单位度 */

        double KalmanAngleX; /* 卡尔曼滤波后的X轴角度 */
        double KalmanAngleY; /* 卡尔曼滤波后的Y轴角度 */
        double GyroAngleX;   /* 陀螺仪积分X轴角度 */
        double GyroAngleY;   /* 陀螺仪积分Y轴角度 */
    } IMU_AData_t;

    /*============================================================================*/
    /*                        I2C GPIO实例结构体                                   */
    /*============================================================================*/

    /**
     * @brief 软件I2C GPIO实例结构体
     */
    typedef struct
    {
        volatile int *SCL; /* SCL引脚指针 */
        volatile int *SDA; /* SDA引脚指针 */
    } I2C_GPIO_Instance_t;

    /*============================================================================*/
    /*                        寄存器操作类型枚举                                   */
    /*============================================================================*/

    /**
     * @brief IMU寄存器操作类型枚举
     */
    typedef enum IMU_OpType
    {
        IMU_OP_WRITE,        /* 写操作 */
        IMU_OP_READ,         /* 读操作 */
        IMU_OP_WRITEBit,     /* 位写操作 */
        IMU_OP_SetSampleRate /* 设置采样率 */
    } IMU_OpType;

    /**
     * @brief 寄存器宽度枚举
     */
    typedef enum
    {
        IMU_Reg_8BIT, /* 8位寄存器 */
        IMU_Reg_16BIT /* 16位寄存器 */
    } IMU_RegWidth;

    /**
     * @brief 寄存器字节序枚举
     */
    typedef enum
    {
        IMU_Reg_BigEndian,    /* 大端序 */
        IMU_Reg_LittleEndian, /* 小端序 */
    } IMU_Reg_EndianType;

    /*============================================================================*/
    /*                        寄存器配置结构体                                     */
    /*============================================================================*/

    /**
     * @brief IMU寄存器配置结构体
     * @details 定义单个寄存器的读写操作配置
     */
    typedef struct
    {
        const char *IMU_Reg_name;      /* 寄存器名称(调试用) */
        IMU_OpType W_R;                /* 操作类型：0写/1读 */
        IMU_RegWidth imu_RegWidth;     /* 寄存器宽度 */
        IMU_Reg_EndianType EndianType; /* 字节序 */
        union
        {
            uint8_t addr_8bit;   /* 8位地址 */
            uint16_t addr_16bit; /* 16位地址 */
        };

        union
        {
            struct
            {
                union
                {
                    uint8_t data_8bit;   /* 8位数据 */
                    uint16_t data_16bit; /* 16位数据 */
                    uint8_t ex_tmp[2];   /* 扩展临时存储 */
                };
            };

            struct
            {
                uint8_t bit_offset; /* 位偏移 */
                uint8_t bit_length; /* 位长度 */
                uint8_t bit_value;  /* 位值 */
            };
        };

    } IMU_RegCfg;

    /*============================================================================*/
    /*                        通信接口枚举                                         */
    /*============================================================================*/

    /**
     * @brief IMU通信接口类型枚举
     */
    typedef enum
    {
        COMM_INTERFACE_HWI2C,   /* 硬件I2C */
        COMM_INTERFACE_HWSPI,   /* 硬件SPI */
        COMM_INTERFACE_SoftI2C, /* 软件I2C */
        COMM_INTERFACE_SoftSPI, /* 软件SPI */
        COMM_INTERFACE_UNKNOWN  /* 未知接口 */
    } IMU_CommInterface;

    /*============================================================================*/
    /*                        IMU原始数据结构体                                    */
    /*============================================================================*/

    /**
     * @brief IMU原始数据基础结构体
     * @details 存储ADC原始值
     */
    typedef struct
    {
        int16_t acc_x;  /* X轴加速度原始值 */
        int16_t acc_y;  /* Y轴加速度原始值 */
        int16_t acc_z;  /* Z轴加速度原始值 */
        int16_t temp;   /* 温度原始值 */
        int16_t gyro_x; /* X轴角速度原始值 */
        int16_t gyro_y; /* Y轴角速度原始值 */
        int16_t gyro_z; /* Z轴角速度原始值 */

    } IMU_DDataBase_t;

    /**
     * @brief IMU原始数据结构体
     * @details 包含基准值和输出值
     */
    typedef struct
    {
        IMU_DDataBase_t Base_data; /* 基准数据(用于零点校准) */
        IMU_DDataBase_t out_data;  /* 输出数据(减去基准后的值) */
    } IMU_DData_t;

    /*============================================================================*/
    /*                        IMU基本信息结构体                                    */
    /*============================================================================*/

    /**
     * @brief IMU基本信息结构体
     * @details 存储IMU传感器的配置信息
     */
    typedef struct
    {
        const char *IMU_name; /* IMU名称字符串 */
        uint8_t slaveid_8bit; /* 8位从机地址 */

        bool useFIFO;   /* 是否使用FIFO */
        bool enableINT; /* 是否使能中断 */

        uint8_t ACC_ADC_Bit;     /* 加速度计ADC位数 */
        uint8_t GYRO_ADC_Bit;    /* 陀螺仪ADC位数 */
        uint8_t acc_scale_max;   /* 加速度计量程，单位g */
        uint16_t gyro_scale_max; /* 陀螺仪量程，单位deg/s */
    } IMU_Info_t;

#ifdef __cplusplus
}
#endif

#endif
