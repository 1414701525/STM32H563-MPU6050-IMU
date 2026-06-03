
```mermaid
flowchart TD
    %% ================= 启动与初始化 =================
    A([系统上电 / MCU复位])
    B[初始化HAL外设\nClock / GPIO / I2C / USART / TIM]
    C[创建IMU实例并绑定默认函数\nIMU_Init_DefaultFunction]
    D[获取MPU6050寄存器配置序列]
    E[执行MPU6050初始化序列\n写寄存器 / 读WHO_AM_I / 复位延时]
    F{初始化成功?}
    G[[错误处理\nLED告警 / 错误计数]]

    A --> B --> C --> D --> E --> F
    F -- 否 --> G

    %% ================= 启动静止校准 =================
    F -- 是 --> H{USE_GYRO_STARTUP_CALIB == 1 ?}
    H -- 否 --> I[使用手动固定bias\nMANUAL_FIXED_BIAS_X/Y]

    H -- 是 --> J[初始化GyroStartupCalib X/Y\nsample_target / max_abs_gyro / max_abs_delta]
    J --> K[循环采样 @100Hz]
    K --> L[读取IMU原始数据\nIMU_Get_GyroAccData]
    L --> M{读取成功?}
    M -- 否 --> K
    M -- 是 --> N[原始数据到物理量\nIMU_EX_AccGyroData]
    N --> O[向X/Y启动校准器推入样本\nGyroStartupCalib_PushSample]
    O --> P{abs gyro 大于 max_abs_gyro\n或 abs delta 大于 max_abs_delta ?}
    P -- 是 --> Q[判定运动\n重置累计统计窗口]
    Q --> K
    P -- 否 --> R[Welford在线更新\nmean / variance / delta_variance]
    R --> S{sample_count 大于等于 target ?}
    S -- 否 --> K
    S -- 是 --> T[输出校准结果\nbias_mean / gyro_noise_std / motion_noise_std / valid]
    T --> U{valid ?}
    U -- 是 --> V[将bias_mean作为fixed_zero_bias\n将噪声写入profile]
    U -- 否 --> I

    %% ================= 主补偿系统初始化 =================
    I --> W[ZeroDriftComp_InitSystem]
    V --> W
    W --> X[加载ZeroDriftConfig默认值]
    X --> Y[加载ZeroDriftProfile默认值]
    Y --> Z[设置dt / tau / 噪声参数 / k系数 / 学习阈值]
    Z --> AA[ZeroDriftProfile_Apply\ntau到alpha/retain\nnoise_std到静止阈值]
    AA --> AB[初始化ZeroDriftComp X/Y]
    AB --> AC[初始化RelativeAngle]
    AC --> AD[[系统Ready,进入实时循环]]

    %% ================= 实时采样主循环 =================
    AD --> AE[等待采样标志 GetSampleFlag]
    AE --> AF{采样时刻到?}
    AF -- 否 --> AE
    AF -- 是 --> AG[ClearSampleFlag]
    AG --> AH[读取MPU6050 14字节原始数据\nacc/temp/gyro]
    AH --> AI{读取成功?}
    AI -- 否 --> AJ[[imu_error_count++\nLED_RED / 本周期退出]]
    AJ --> AE
    AI -- 是 --> AK[原始数据到物理量\nacc单位g, gyro单位deg/s, temp单位raw]
    AK --> AL[温度换算\ntemp_degC = raw/340 + 36.53]

    %% ================= doubleIntegral 主补偿器 =================
    AL --> BA
    subgraph ZDC [doubleIntegral.c 主零漂补偿流程 X/Y轴各一份]
        BA[/输入: raw_gyro, temperature, dt,\nfixed_zero_bias, 配置参数/]
        BB[采样周期保护 GetDt]
        BC[固定零偏补偿\ngyro_after_fixed = raw - fixed_zero_bias]
        BD[温度前馈补偿\ntemp_bias = b0 + b1乘以T-Tref]
        BE[得到预处理输入\ngyro_after_temp = gyro_after_fixed - temp_bias]

        BF[首样本状态初始化\noutput_lp / detect_lp / last_detect_input]

        BG[输出支路低通\noutput_lp += out_alpha乘以in-output_lp]
        BH[检测支路低通\ndetect_lp += det_alpha乘以in-detect_lp]
        BI[检测支路高通\ndetect_hp = hp_alpha乘以detect_hp + in - last_in]
        BJ[高通幅值\nhp_motion = detect_hp的绝对值]
        BK[运动能量平滑\nmotion_energy += motion_alpha乘以hp_motion-motion_energy]

        BL[残差\nresidual = detect_lp - bias_online]
        BM[一次积分观测量/调试量\nfirst_integral = decay*first_integral + residual*dt]

        BN[静止置信度原始值\nc1 = 1-detect_lp绝对值/gyro_thresh\nc2 = 1-motion_metric绝对值/motion_thresh\nstatic_conf_raw = clamp c1 乘以 clamp c2]
        BO[静止置信度平滑\nstatic_conf = conf_alpha*old + 1-conf_alpha乘以raw]
        BP[学习权重\nlearn_weight = clamp static_conf]

        BQ{运动状态机\nmoving / transition / static}
        BR[moving到transition\nif conf 大于等于 0.28]
        BS[transition到static\nif conf 大于等于 0.68]
        BT[static到transition\nif conf 小于 0.50]
        BU[transition到moving\nif conf 小于 0.12]

        BV[慢残差跟踪\nresidual_slow += slow_alpha*(residual-residual_slow)]
        BW{motion_state == static\n且 static_conf 大于等于 learn_threshold ?}
        BX[允许更新bias_target]
        BY[transition阶段弱跟踪\nstate_blend = 0.35*static_conf]
        BZ[计算有效学习率\nk_eff = k_motion + k_static-k_motion乘以state_blend]
        CA[更新bias_target并限幅\nbias_target += k_eff*learn_weight*residual_slow*dt]
        CB[计算有效速率限制\nrate_limit_eff = rate_motion + rate_static-rate_motion乘以state_blend]
        CC[在线零偏跟踪目标值\nbias_online = RateLimit(bias_online, bias_target, rate_limit_eff*dt)]

        CD[/输出: final_gyro = output_lp - bias_online\n附带状态量: static_conf / motion_state\nbias_target / bias_online/]

        BA --> BB --> BC --> BD --> BE --> BF
        BF --> BG --> BH --> BI --> BJ --> BK --> BL --> BM --> BN --> BO --> BP --> BQ
        BQ --> BR --> BV
        BQ --> BS --> BV
        BQ --> BT --> BV
        BQ --> BU --> BV
        BV --> BW
        BW -- 是 --> BX --> BZ --> CA --> CB --> CC --> CD
        BW -- 否 --> BY --> BZ --> CB --> CC --> CD
    end

    %% ================= 后级角度链路 =================
    CD --> DA[补偿后 gyro_x/y 回写\nGyroAData.gyro_x / gyro_y]

    DA --> DB[旧链路:累计积分角\nIMU_Calculate_Angle_From_Gyro]
    DA --> DC

    subgraph RAL [relativeAngle.c 相对变化角流程]
        DC[/输入: compensated gyro_x, gyro_y, dt/]
        DD[采样周期保护]
        DE[计算泄漏因子\nleak = tau / tau + dt]
        DF[泄漏积分状态更新\nangle_state = leak*angle_state + gyro*dt]
        DG[角度限幅 clamp 正负angle_limit]
        DH[预测角前视补偿\nangle_pred = angle + gyro*predict_time_sec]
        DI[/输出: angle_x/y, angle_pred_x/y/]

        DC --> DD --> DE --> DF --> DG --> DH --> DI
    end

    DB --> DJ[/累计角输出\nGyroAngleX / GyroAngleY/]
    DI --> DK[/相对变化角输出\nangle_x/y, angle_pred_x/y/]
    DJ --> DL[[串口打印 / 上位机显示 / 控制使用]]
    DK --> DL
    DL --> AE
```
