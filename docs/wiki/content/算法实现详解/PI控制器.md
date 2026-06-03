# PI控制器

<cite>
**本文引用的文件**
- [IMU_HAL.h](file://IMU/Inc/IMU_HAL.h)
- [IMU_HAL.c](file://IMU/Src/IMU_HAL.c)
- [IMU_struct.h](file://IMU/Inc/IMU_struct.h)
- [IMU_BiasCalib.h](file://IMU/Inc/IMU_BiasCalib.h)
- [IMU_ZeroBiasCalib.h](file://IMU/Inc/IMU_ZeroBiasCalib.h)
- [IMU_BiasCalib.c](file://IMU/Src/IMU_BiasCalib.c)
- [IMU_ZeroBiasCalib.c](file://IMU/Src/IMU_ZeroBiasCalib.c)
- [doubleIntegral.h](file://IMU/Inc/doubleIntegral.h)
- [zeroDriftProfile.h](file://IMU/Inc/zeroDriftProfile.h)
- [main.c](file://Core/Src/main.c)
</cite>

## 目录
1. [简介](#简介)
2. [项目结构](#项目结构)
3. [核心组件](#核心组件)
4. [架构总览](#架构总览)
5. [详细组件分析](#详细组件分析)
6. [依赖关系分析](#依赖关系分析)
7. [性能考虑](#性能考虑)
8. [故障排查指南](#故障排查指南)
9. [结论](#结论)
10. [附录](#附录)

## 简介
本文件围绕STM32H563_MPU6050项目中的PI控制器展开，系统性梳理其控制理论基础、离散化实现、参数整定与稳定性保障，并结合项目中零漂补偿的整体架构，说明PI控制器在零漂补偿中的定位与作用边界。同时给出调参建议、仿真与实验对比思路、性能评估指标与故障诊断方法，帮助读者在嵌入式平台上正确设计与部署PI控制器。

## 项目结构
本项目采用分层组织方式：
- 接口与数据结构层：定义控制器与数据类型（如PI控制器结构体、姿态数据结构等）
- 控制算法层：包含PI控制器、零偏估计与补偿（含滑动窗口、状态机、指数衰减等）
- 应用集成层：主循环中初始化系统、配置参数、驱动传感器与打印调试信息

```mermaid
graph TB
subgraph "接口与数据结构"
H1["IMU_HAL.h"]
S1["IMU_struct.h"]
D1["doubleIntegral.h"]
Z1["IMU_BiasCalib.h"]
Z2["IMU_ZeroBiasCalib.h"]
end
subgraph "控制算法实现"
C1["IMU_HAL.c<br/>PI控制器实现"]
C2["IMU_BiasCalib.c<br/>动态零偏估计"]
C3["IMU_ZeroBiasCalib.c<br/>状态机零偏估计"]
C4["doubleIntegral.c<br/>双积分零漂补偿"]
end
subgraph "应用集成"
M1["main.c<br/>系统初始化与演示"]
end
H1 --> C1
S1 --> C1
D1 --> C4
Z1 --> C2
Z2 --> C3
H1 --> C2
H1 --> C3
H1 --> C4
M1 --> H1
M1 --> D1
M1 --> Z1
M1 --> Z2
```

**图示来源**
- [IMU_HAL.h:94-98](file://IMU/Inc/IMU_HAL.h#L94-L98)
- [IMU_HAL.c:716-768](file://IMU/Src/IMU_HAL.c#L716-L768)
- [IMU_struct.h:61-73](file://IMU/Inc/IMU_struct.h#L61-L73)
- [IMU_BiasCalib.h:15-63](file://IMU/Inc/IMU_BiasCalib.h#L15-L63)
- [IMU_ZeroBiasCalib.h:19-63](file://IMU/Inc/IMU_ZeroBiasCalib.h#L19-L63)
- [IMU_BiasCalib.c:52-227](file://IMU/Src/IMU_BiasCalib.c#L52-L227)
- [IMU_ZeroBiasCalib.c:84-293](file://IMU/Src/IMU_ZeroBiasCalib.c#L84-L293)
- [doubleIntegral.h:105-159](file://IMU/Inc/doubleIntegral.h#L105-L159)
- [main.c:158-294](file://Core/Src/main.c#L158-L294)

**章节来源**
- [IMU_HAL.h:94-98](file://IMU/Inc/IMU_HAL.h#L94-L98)
- [IMU_HAL.c:716-768](file://IMU/Src/IMU_HAL.c#L716-L768)
- [IMU_struct.h:61-73](file://IMU/Inc/IMU_struct.h#L61-L73)
- [IMU_BiasCalib.h:15-63](file://IMUI_BiasCalib.h#L15-L63)
- [IMU_ZeroBiasCalib.h:19-63](file://IMU/Inc/IMU_ZeroBiasCalib.h#L19-L63)
- [IMU_BiasCalib.c:52-227](file://IMU/Src/IMU_BiasCalib.c#L52-L227)
- [IMU_ZeroBiasCalib.c:84-293](file://IMU/Src/IMU_ZeroBiasCalib.c#L84-L293)
- [doubleIntegral.h:105-159](file://IMU/Inc/doubleIntegral.h#L105-L159)
- [main.c:158-294](file://Core/Src/main.c#L158-L294)

## 核心组件
- PI控制器结构体与接口
  - 结构体字段包含比例增益Kp、积分增益Ki、三轴积分项与输出补偿量，以及积分限幅上限
  - 接口包括初始化、更新、重置
- 零偏估计与补偿
  - 滑动窗口方差估计、指数衰减估计、状态机估计（准静止/静止）
  - 低通滤波器用于估计慢变零偏，PI控制器预留接口但未直接参与补偿
- 应用集成
  - 主程序中初始化零漂补偿系统，配置参数与打印调试窗口平均值

**章节来源**
- [IMU_struct.h:61-73](file://IMU/Inc/IMU_struct.h#L61-L73)
- [IMU_HAL.h:94-98](file://IMU/Inc/IMU_HAL.h#L94-L98)
- [IMU_HAL.c:716-768](file://IMU/Src/IMU_HAL.c#L716-L768)
- [IMU_BiasCalib.h:15-63](file://IMU/Inc/IMU_BiasCalib.h#L15-L63)
- [IMU_ZeroBiasCalib.h:19-63](file://IMU/Inc/IMU_ZeroBiasCalib.h#L19-L63)
- [IMU_BiasCalib.c:52-227](file://IMU/Src/IMU_BiasCalib.c#L52-L227)
- [IMU_ZeroBiasCalib.c:84-293](file://IMU/Src/IMU_ZeroBiasCalib.c#L84-L293)
- [main.c:158-294](file://Core/Src/main.c#L158-L294)

## 架构总览
PI控制器在本项目中的角色是“可选的零偏估计反馈路径”。项目主要采用滑动窗口与状态机估计零偏，通过低通滤波器进行慢变零偏估计，并在姿态补偿阶段直接减去估计的零偏。PI控制器的输出补偿在补偿函数中被注释掉，表明其当前未作为主补偿路径使用。

```mermaid
sequenceDiagram
participant Main as "主循环(main.c)"
participant HAL as "IMU接口(IMU_HAL.c)"
participant LPF as "低通零偏估计"
participant PI as "PI控制器"
participant Angle as "姿态数据"
Main->>HAL : 初始化系统与参数
HAL->>LPF : 更新零偏估计
HAL->>PI : 可选：更新PI输出(当前被注释)
HAL->>Angle : 应用补偿 gyro -= (fixed_bias + lpf_bias)
Note over HAL,Angle : 当前未启用PI作为补偿源
```

**图示来源**
- [IMU_HAL.c:816-828](file://IMU/Src/IMU_HAL.c#L816-L828)
- [IMU_HAL.c:716-768](file://IMU/Src/IMU_HAL.c#L716-L768)
- [main.c:158-294](file://Core/Src/main.c#L158-L294)

**章节来源**
- [IMU_HAL.c:816-828](file://IMU/Src/IMU_HAL.c#L816-L828)
- [IMU_HAL.c:716-768](file://IMU/Src/IMU_HAL.c#L716-L768)
- [main.c:158-294](file://Core/Src/main.c#L158-L294)

## 详细组件分析

### PI控制器类图
```mermaid
classDiagram
class PI_Controller_t {
+double Kp
+double Ki
+double integral_x
+double integral_y
+double integral_z
+double max_integral
+double bias_correction_x
+double bias_correction_y
+double bias_correction_z
}
class IMU_HAL {
+PI_Controller_Init(pi, Kp, Ki, max_integral)
+PI_Controller_Update(pi, gyro_x, gyro_y, gyro_z, reference)
+PI_Controller_Reset(pi)
+IMU_Compensate_Bias(lpf, pi, angle_data)
}
IMU_HAL --> PI_Controller_t : "使用"
```

**图示来源**
- [IMU_struct.h:61-73](file://IMU/Inc/IMU_struct.h#L61-L73)
- [IMU_HAL.h:94-98](file://IMU/Inc/IMU_HAL.h#L94-L98)
- [IMU_HAL.c:716-768](file://IMU/Src/IMU_HAL.c#L716-L768)

**章节来源**
- [IMU_struct.h:61-73](file://IMU/Inc/IMU_struct.h#L61-L73)
- [IMU_HAL.h:94-98](file://IMU/Inc/IMU_HAL.h#L94-L98)
- [IMU_HAL.c:716-768](file://IMU/Src/IMU_HAL.c#L716-L768)

### PI控制器更新序列图
```mermaid
sequenceDiagram
participant Caller as "调用者"
participant PI as "PI控制器"
participant Out as "补偿输出"
Caller->>PI : PI_Controller_Init(Kp, Ki, max_integral)
loop 每个采样周期
Caller->>PI : PI_Controller_Update(gyro_x, gyro_y, gyro_z, reference)
PI->>PI : 计算误差 e = reference - gyro
PI->>PI : integral += e * Ki
PI->>PI : integral限幅
PI->>Out : 输出 bias_correction = e*Kp + integral
end
```

**图示来源**
- [IMU_HAL.c:737-768](file://IMU/Src/IMU_HAL.c#L737-L768)

**章节来源**
- [IMU_HAL.c:737-768](file://IMU/Src/IMU_HAL.c#L737-L768)

### 零偏估计与补偿流程（滑动窗口法）
```mermaid
flowchart TD
Start(["开始"]) --> AccMag["计算加速度模值与偏差"]
AccMag --> UpdateAccWin["更新加速度滑动窗口"]
UpdateAccWin --> UpdateGyroWin["更新陀螺仪滑动窗口"]
UpdateGyroWin --> CheckInit{"缓冲区初始化完成？"}
CheckInit --> |否| Wait["等待缓冲区填满"] --> UpdateGyroWin
CheckInit --> |是| VarCalc["计算陀螺仪方差"]
VarCalc --> Gain["基于方差与加速度偏差计算自适应增益"]
Gain --> BiasDelta["计算零偏增量 delta = gain*(avg_gyro - bias)"]
BiasDelta --> StepLimit["限制单步更新幅度与变化率"]
StepLimit --> Integrate["更新零偏估计"]
Integrate --> End(["结束"])
```

**图示来源**
- [IMU_BiasCalib.c:131-227](file://IMU/Src/IMU_BiasCalib.c#L131-L227)

**章节来源**
- [IMU_BiasCalib.c:131-227](file://IMU/Src/IMU_BiasCalib.c#L131-L227)

### 零偏估计与补偿流程（状态机法）
```mermaid
flowchart TD
S0(["初始状态 MOVING"]) --> DetectQuasi["检测准静止状态"]
DetectQuasi --> QS{"进入准静止？"}
QS --> |是| StayQS["保持准静止计时"]
QS --> |否| S0
StayQS --> QS2Static["持续达到准静止时长"]
QS2Static --> Static["进入静止状态 STATIONARY"]
Static --> DetectExit["检测退出条件"]
DetectExit --> Exit{"退出静止？"}
Exit --> |是| S0
Exit --> |否| Blend["根据状态选择混合系数更新零偏"]
Blend --> Static
```

**图示来源**
- [IMU_ZeroBiasCalib.c:202-284](file://IMU/Src/IMU_ZeroBiasCalib.c#L202-L284)

**章节来源**
- [IMU_ZeroBiasCalib.c:202-284](file://IMU/Src/IMU_ZeroBiasCalib.c#L202-L284)

### 零漂补偿在姿态融合中的位置
```mermaid
graph LR
Raw["原始角速度(gyro_x, gyro_y, gyro_z)"] --> LPF["低通滤波零偏估计"]
Raw --> Comp["姿态补偿: 减去固定+估计零偏"]
Comp --> Angle["积分得到角度(GyroAngleX, GyroAngleY)"]
Angle --> Fusion["与加速度计角度融合"]
```

**图示来源**
- [IMU_HAL.c:816-828](file://IMU/Src/IMU_HAL.c#L816-L828)

**章节来源**
- [IMU_HAL.c:816-828](file://IMU/Src/IMU_HAL.c#L816-L828)

## 依赖关系分析
- PI控制器依赖于IMU数据结构与接口声明
- 零偏估计模块（滑动窗口/状态机）独立于PI控制器，二者均可作为零偏估计手段
- 姿态补偿函数同时支持低通滤波与PI控制器两种路径，当前未启用PI路径

```mermaid
graph TB
PI["PI控制器(IMU_HAL.c)"] --> Struct["数据结构(IMU_struct.h)"]
PI --> HAL["接口声明(IMU_HAL.h)"]
LPF["低通零偏估计"] --> HAL
SC["滑动窗口零偏估计(IMU_BiasCalib.c)"] --> HAL
SM["状态机零偏估计(IMU_ZeroBiasCalib.c)"] --> HAL
HAL --> Comp["姿态补偿(IMU_HAL.c)"]
```

**图示来源**
- [IMU_HAL.c:716-768](file://IMU/Src/IMU_HAL.c#L716-L768)
- [IMU_struct.h:61-73](file://IMU/Inc/IMU_struct.h#L61-L73)
- [IMU_HAL.h:94-98](file://IMU/Inc/IMU_HAL.h#L94-L98)
- [IMU_BiasCalib.c:52-227](file://IMU/Src/IMU_BiasCalib.c#L52-L227)
- [IMU_ZeroBiasCalib.c:84-293](file://IMU/Src/IMU_ZeroBiasCalib.c#L84-L293)

**章节来源**
- [IMU_HAL.c:716-768](file://IMU/Src/IMU_HAL.c#L716-L768)
- [IMU_struct.h:61-73](file://IMU/Inc/IMU_struct.h#L61-L73)
- [IMU_HAL.h:94-98](file://IMU/Inc/IMU_HAL.h#L94-L98)
- [IMU_BiasCalib.c:52-227](file://IMU/Src/IMU_BiasCalib.c#L52-L227)
- [IMU_ZeroBiasCalib.c:84-293](file://IMU/Src/IMU_ZeroBiasCalib.c#L84-L293)

## 性能考虑
- 数值稳定性
  - 积分项采用硬限幅，防止积分饱和导致的超调与振荡
  - 限幅值max_integral应结合系统带宽与允许的最大补偿量设定
- 采样周期与增益匹配
  - Ki与采样周期dt成正比，增大dt会放大积分累积，需相应提高max_integral或降低Ki
- 抗饱和策略
  - 有条件时可引入反积分饱和（如当控制量接近限幅时停止积分），以提升动态响应
- 实时性
  - PI更新为O(1)，计算开销小，适合高频中断场景
- 与零偏估计的协同
  - 若启用PI作为零偏估计反馈，需保证估计误差（gyro_avg - bias）的稳定性，避免PI对噪声敏感

[本节为通用指导，不直接分析具体文件]

## 故障排查指南
- 零偏估计异常
  - 检查滑动窗口大小与初始化计数，确保缓冲区填满后再进行估计
  - 核查加速度偏差阈值与自适应增益参数，避免运动时误触发
- 积分饱和
  - 若观察到补偿输出长时间处于限幅边界，适当降低Ki或增大max_integral
  - 检查reference是否为0，以及gyro量级是否过大
- 补偿未生效
  - 确认补偿函数中是否执行了减法操作，以及fixed_bias与lpf_bias是否合理
  - 当前补偿函数中PI路径被注释，若需启用需取消注释并正确传参

**章节来源**
- [IMU_BiasCalib.c:172-227](file://IMU/Src/IMU_BiasCalib.c#L172-L227)
- [IMU_ZeroBiasCalib.c:202-284](file://IMU/Src/IMU_ZeroBiasCalib.c#L202-L284)
- [IMU_HAL.c:816-828](file://IMU/Src/IMU_HAL.c#L816-L828)

## 结论
本项目以滑动窗口与状态机为主导的零偏估计方案，辅以低通滤波器进行慢变零偏跟踪。PI控制器在当前实现中作为可选路径存在，未直接参与补偿。若需要引入PI以增强零偏估计的收敛速度或抑制稳态误差，可在补偿函数中启用PI路径，并结合积分限幅与参数整定策略，确保系统稳定与鲁棒。

[本节为总结性内容，不直接分析具体文件]

## 附录

### 控制理论要点与离散化实现
- 基本原理
  - 比例项：即时响应误差，提高系统响应速度
  - 积分项：累积历史误差，消除稳态偏差
- 离散化实现
  - 误差 e[k] = r − y[k]
  - 积分更新 i[k] = i[k−1] + K_i · e[k]
  - 输出 u[k] = K_p · e[k] + i[k]
  - 积分限幅：|i[k]| ≤ I_max
- 稳定性与参数选择
  - Kp过大易振荡，Ki过大易饱和；应先整定Kp，再引入Ki并逐步增大
  - I_max应覆盖最大允许补偿量，避免饱和引起的超调

[本节为概念性说明，不直接分析具体文件]

### 参数Kp、Ki选择原则与调优方法
- 步骤1：设置Ki=0，逐步增大Kp直至获得满意的瞬态响应
- 步骤2：引入Ki，从小值开始，观察稳态误差与超调，逐步增大
- 步骤3：若出现饱和，增大I_max或降低Ki
- 步骤4：在不同工况下验证，必要时采用自适应增益（参考滑动窗口法中的自适应增益思想）

[本节为通用指导，不直接分析具体文件]

### 积分饱和现象与防护
- 现象：积分项持续累积导致控制输出长时间处于限幅边界
- 防护：硬限幅、反积分饱和（当输出接近限幅时暂停积分）、抗积分饱和的条件积分
- 实现：在PI更新中加入积分限幅判断

**章节来源**
- [IMU_HAL.c:744-768](file://IMU/Src/IMU_HAL.c#L744-L768)

### 控制效果仿真与实验对比
- 仿真：搭建离散PI系统，分别设置不同Kp/Ki组合，记录阶跃响应的上升时间、超调量、稳态误差
- 实验：在静态与动态条件下采集gyro数据，对比启用/禁用PI补偿的累积角度漂移
- 指标：角度漂移率、稳态误差、超调峰值、调节时间

[本节为方法学建议，不直接分析具体文件]

### 控制器性能评估指标与故障诊断
- 指标
  - 零偏估计误差：bias_est − bias_true
  - 累积角度误差：θ_integrated − θ_true
  - 稳态波动：标准差或峰峰值
- 故障诊断
  - 零偏估计发散：检查窗口大小、阈值与增益
  - 积分饱和：检查Ki与I_max设置
  - 补偿失效：确认补偿函数路径与参数传递

[本节为通用指导，不直接分析具体文件]