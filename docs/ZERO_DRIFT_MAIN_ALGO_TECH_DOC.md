# 陀螺仪零漂补偿主算法技术说明

## 0. 文档定位与分析边界

本文档基于当前工程实际源码实现编写，面向以下两类使用场景：

- 嵌入式算法开发：用于理解当前零漂补偿主算法的模块边界、状态更新机制、参数设计思想与调参逻辑。
- 技术专利交底：用于提炼当前方案相较于固定偏置补偿或单级滤波补偿的结构性改进点与工程实现特征。

本文档重点分析以下模块：

- `IMU/Src/doubleIntegral.c`：在线零漂补偿主算法
- `IMU/Src/zeroDriftProfile.c`：画像参数到底层滤波参数的映射
- `IMU/Src/gyroStartupCalib.c`：启动静止校准
- `IMU/Src/relativeAngle.c`：相对变化角计算
- `Core/Src/main.c`：系统初始化、参数装配、主循环调用关系
- `IMU/Src/IMU_HAL.c`：原始数据读取、物理量转换、后级累计角链路

本文档不将 `IMU_ZeroBiasCalib.c` 作为当前主流程核心组成部分展开。该模块在当前工程中未被接入本条主补偿链路，故仅作边界说明，不参与主算法架构分析。

需要特别说明的是，当前 `main.c` 中默认编译开关 `USE_GYRO_STARTUP_CALIB = 0`，即默认固件运行时跳过启动静止校准，直接使用手工固定 bias。本文档在描述时，将区分：

- 当前源码所体现的完整算法架构
- 当前默认编译选项下的实际启用路径

二者不矛盾。前者用于说明算法系统设计，后者用于说明当前工程默认运行形态。

---

## 1. 算法整体架构和工作原理

### 1.1 系统级总体目标

当前零漂补偿主算法的核心目标不是单纯地“对原始角速度做平滑”，而是构建一套面向实时积分应用的在线零偏观测器，使系统能够同时满足以下要求：

- 在上电静止阶段，尽可能可靠地建立固定零偏与噪声画像；
- 在运行过程中，持续估计固定零偏和温度前馈之后的剩余慢漂；
- 在静止阶段允许学习零偏；
- 在运动阶段抑制误学习，避免把真实角运动误吸收到 bias 中；
- 最终输出适合后级积分的补偿后角速度 `final_gyro`。

因此，本算法本质上是一个“静止可信学习、运动受抑更新、输出连续受限”的在线零偏补偿框架。

### 1.2 系统级数据流

从系统级角度，当前 IMU 数据处理主链路可表示为：

```text
MPU6050 原始寄存器数据
    -> IMU_HAL 原始读取
    -> IMU_HAL 数字量到物理量换算
    -> 启动静止校准（可选）
    -> ZeroDriftProfile 参数画像映射
    -> ZeroDriftComp 在线零漂补偿
    -> 补偿后角速度 final_gyro
    -> 后级累计角链路 / 相对变化角链路
```

进一步细化后，单轴零漂补偿数据流为：

```text
raw_gyro
    -> 固定零偏补偿
    -> 温度前馈补偿
    -> 输出支路低通 output_lp
    -> 在线零偏 bias_online 扣除
    -> final_gyro
```

与输出链并行存在的检测链路为：

```text
raw_gyro
    -> 固定零偏补偿
    -> 温度前馈补偿
    -> 检测支路低通 detect_lp
    -> 高通 detect_hp
    -> 高频运动幅值 hp_motion
    -> 运动能量 motion_energy
    -> 静止置信度 / 状态机 / bias_target 学习门控
```

### 1.3 模块职责划分

| 模块 | 输入 | 输出 | 核心职责 |
|---|---|---|---|
| `IMU_HAL.c` | MPU6050 寄存器原始值 | `gyro_x/y/z`、累计角 | 原始数据读取、零基线相减、物理量换算、梯形积分累计角 |
| `gyroStartupCalib.c` | 启动阶段静止角速度样本 | `bias_mean`、`gyro_noise_std`、`motion_noise_std` | 在上电静止窗口内统计零偏与噪声画像 |
| `zeroDriftProfile.c` | 高层时间常数、噪声标准差、阈值系数 | `alpha/retain`、静止阈值 | 将物理语义参数映射到底层离散滤波器与门限 |
| `doubleIntegral.c` | 单轴角速度、温度、采样周期 | `final_gyro`、`bias_target`、`bias_online` 及内部状态 | 在线零漂补偿主算法 |
| `relativeAngle.c` | X/Y 轴补偿后角速度 | `angle_x/y`、`angle_pred_x/y` | 计算短时相对变化角与预测角 |
| `main.c` | 模块接口与工程参数 | 系统初始化和调用顺序 | 参数装配、启动校准调度、主循环串接 |

### 1.4 `main.c` 中的调用关系

当前工程主流程在 `main.c` 中可归纳为以下顺序：

1. 初始化 HAL、I2C、串口、定时器等底层硬件。
2. 初始化 MPU6050 实例和默认函数指针。
3. 对 MPU6050 完成寄存器配置。
4. 根据 `USE_GYRO_STARTUP_CALIB` 决定是否执行启动静止校准。
5. 调用 `ZeroDriftComp_InitSystem()`：
   - 装配 `ZeroDriftConfig_t`
   - 装配 `ZeroDriftProfile_t`
   - 将启动校准结果回填到 Profile
   - 调用 `ZeroDriftProfile_Apply()`
   - 初始化 X/Y 两个 `ZeroDriftComp_t`
   - 初始化 `RelativeAngleState_t`
6. 进入 100 Hz 主循环。
7. 每次采样周期：
   - 读取 IMU 原始数据
   - 换算为物理量
   - 计算温度
   - 分别对 X/Y 轴调用 `ZeroDriftComp_UpdateEx()`
   - 将补偿后的角速度送入 `IMU_Calculate_Angle_From_Gyro()`
   - 将补偿后的角速度送入 `RelativeAngle_Update()`
   - 输出累计角与变化角

### 1.5 启动静止校准、参数画像映射、在线补偿、角度输出的主线关系

从设计意图上，主线应理解为：

```text
启动静止校准
    -> 得到 fixed bias 与 noise profile
    -> 参数画像映射
    -> 在线零漂补偿
    -> 角度输出
```

其中：

- 启动静止校准负责给出“初值”和“环境画像”；
- 参数画像映射负责把高层物理语义参数转换为底层滤波系数与阈值；
- 在线零漂补偿负责运行期剩余慢漂的学习与抑制；
- 角度输出层负责把 `final_gyro` 转换成可用的角度观测量。

### 1.6 双支路结构的设计目的和差异

当前主算法最关键的结构之一是双支路设计。

#### 1.6.1 输出支路

输出支路由 `output_lp` 构成，特点如下：

- 使用较快的一阶低通；
- 优先保证实时性和输出平滑性；
- 直接参与最终输出；
- 不直接决定是否学习 bias。

其设计目标是生成一个适合积分使用的低延迟角速度基底。

#### 1.6.2 检测支路

检测支路由 `detect_lp + detect_hp + motion_energy` 构成，特点如下：

- 低通分支用于提取低频 bias 证据；
- 高通分支用于提取运动证据；
- 运动能量分支用于增强对持续运动的感知；
- 不直接输出给后级积分，而是服务于静止判断和学习门控。

其设计目标是以较高稳健性判定当前样本是否适合学习零偏。

#### 1.6.3 双支路结构的必要性

如果单一路径同时负责“最终输出”和“静止检测”，则会出现矛盾：

- 若滤波器调得很快，则输出延迟小，但检测不稳，容易把运动误识别为 bias；
- 若滤波器调得很慢，则检测稳健，但输出链路延迟大，影响角度积分实时性。

双支路将两类目标显式解耦：

- 输出支路服务实时性；
- 检测支路服务稳健性。

这是当前方案区别于简单单低通补偿的重要结构特点。

### 1.7 累计角链路与相对变化角链路的区别

补偿后的角速度 `final_gyro` 在当前工程中被送入两条不同的角度链路。

#### 1.7.1 累计角链路

由 `IMU_Calculate_Angle_From_Gyro()` 实现，特点为：

- 连续对角速度做梯形积分；
- 表示长期累计角位移；
- 超出 `[-180, 180]` 后做回绕；
- 不具备自动回零特性。

#### 1.7.2 相对变化角链路

由 `RelativeAngle_Update()` 实现，特点为：

- 对角速度做泄漏积分；
- 只保留最近一小段时间的运动历史；
- 当角速度归零后，内部状态逐渐回零；
- 更适合表达短窗变化趋势和前视预测。

因此，累计角适用于“长期角位移积累”，相对变化角适用于“局部变化趋势表征”。两者输入相同，但数学含义完全不同，不应混用。

---

## 2. 详细的数学公式推导

### 2.1 记号定义

设第 `k` 个采样周期的量如下：

- `g_raw[k]`：原始角速度，单位 `deg/s`
- `T[k]`：温度，单位 `°C`
- `Δt`：采样周期，单位 `s`
- `b_fix`：固定零偏
- `b_T[k]`：温度前馈补偿量
- `g[k]`：固定零偏与温漂补偿后的角速度
- `b_tar[k]`：目标零偏
- `b_on[k]`：在线输出零偏
- `final_gyro[k]`：最终补偿后角速度

定义标准限幅函数：

```text
clamp(x, l, u) = min(max(x, l), u)
```

定义当前工程使用的速率限制函数：

```text
RateLimit(current, target, max_step)
    = current + clamp(target - current, -max_step, max_step)
```

### 2.2 固定零偏补偿公式

固定零偏补偿先对原始角速度做常量偏移扣除：

```text
g_fix[k] = g_raw[k] - b_fix
```

其中 `b_fix` 来自以下两类来源之一：

- 启动静止校准得到的 `bias_mean`
- 手工配置的 `MANUAL_FIXED_BIAS_X/Y`

物理意义是先剥离确定性较强的固定偏差，使在线观测器只处理剩余慢漂。

### 2.3 温度前馈补偿公式

温漂前馈模型采用一阶仿射形式：

```text
b_T[k] = b0 + b1 * (T[k] - T_ref)
```

考虑使能开关后的表达式为：

```text
if temp_enable == 1:
    b_T[k] = b0 + b1 * (T[k] - T_ref)
else:
    b_T[k] = 0
```

于是温漂补偿后的角速度为：

```text
g[k] = g_raw[k] - b_fix - b_T[k]
```

该前馈项用于在在线学习之前先去除已知温度相关 bias，降低后续慢残差负担。当前工程中框架已经启用，但 `temp_b0 = 0`、`temp_b1 = 0`，因此运行时数值上等效为零补偿。

### 2.4 输出支路低通公式

输出支路使用一阶离散低通：

```text
output_lp[k] = output_lp[k-1] + out_alpha * (g[k] - output_lp[k-1])
```

等价写法为：

```text
output_lp[k] = (1 - out_alpha) * output_lp[k-1] + out_alpha * g[k]
```

其中：

- `out_alpha` 为更新系数，取值范围 `(0, 1]`
- `out_alpha` 越大，输出越快，噪声通过也越多
- `out_alpha` 越小，输出越稳，但延迟越大

该支路直接决定后续 `final_gyro` 的动态响应。

### 2.5 检测支路低通公式

检测支路低通同样是一阶离散低通：

```text
detect_lp[k] = detect_lp[k-1] + det_alpha * (g[k] - detect_lp[k-1])
```

其设计比输出支路更偏向低频稳定性。`detect_lp` 主要承担两个任务：

- 提供低频 bias 观测证据
- 参与静止置信度与残差计算

### 2.6 高通更新公式

检测支路高通使用 retain 形式实现：

```text
detect_hp[k] = hp_alpha * (detect_hp[k-1] + g[k] - g[k-1])
```

其中：

- `hp_alpha` 实际是 retain 系数，取值范围 `(0,1]`
- `g[k-1]` 在代码中由 `last_detect_input` 保存

该式的物理意义是保留快速变化项，抑制直流和慢变化项。因此：

- 当角速度主要体现为零偏慢漂时，高通输出趋近于零；
- 当出现真实运动或扰动时，高通输出显著上升。

### 2.7 运动能量平滑公式

先计算高通绝对值：

```text
hp_motion[k] = |detect_hp[k]|
```

再对其做平滑，得到运动能量：

```text
motion_energy[k] = motion_energy[k-1]
                 + motion_alpha * (hp_motion[k] - motion_energy[k-1])
```

当前代码将单次高通幅值与平滑能量结合为统一运动度量：

```text
motion_metric[k] = max(hp_motion[k], motion_energy[k])
```

这样可同时兼顾：

- 对突发运动的敏感性
- 对持续振动的稳健性

### 2.8 残差与慢残差跟踪公式

当前工程中的残差定义为：

```text
residual[k] = detect_lp[k] - bias_online[k-1]
```

注意这里使用的是“本周期更新后的 `detect_lp`”与“上一拍的 `bias_online`”，这与代码执行顺序一致。

然后对残差进行慢速跟踪：

```text
residual_slow[k] = residual_slow[k-1]
                 + residual_slow_alpha * (residual[k] - residual_slow[k-1])
```

其物理意义是：

- `residual` 表示当前检测链与在线 bias 之间的瞬时偏差；
- `residual_slow` 表示慢变化 bias 证据；
- 学习器不直接对瞬时残差学习，而对慢残差学习，从而抑制短时扰动。

### 2.9 一次积分观测公式

当前代码保留了一个一次积分状态 `first_integral`，仅用于调试观测，不参与当前主学习逻辑：

```text
first_integral[k] = integral1_decay * first_integral[k-1] + residual[k] * Δt
```

并做限幅：

```text
first_integral[k] = clamp(first_integral[k], -integral1_max, integral1_max)
```

从数学结构看，这是一种带泄漏与限幅的积分器，用于观察残差累积趋势。当前 `ComputeStaticConf()` 保留该变量的接口参数，但源码中未实际使用。

### 2.10 静止置信度计算公式

当前静止置信度原始值由两个因子相乘得到。

#### 2.10.1 低频角速度静止因子

```text
c1[k] = 1 - |detect_lp[k]| / stationary_gyro_thresh
c1[k] = clamp(c1[k], 0, 1)
```

其含义是：

- 若 `|detect_lp|` 很小，则说明低频角速度接近零，偏向静止；
- 若 `|detect_lp|` 接近或超过阈值，则该项迅速下降到 0。

#### 2.10.2 运动证据静止因子

```text
c2[k] = 1 - |motion_metric[k]| / stationary_motion_thresh
c2[k] = clamp(c2[k], 0, 1)
```

其含义是：

- 若高通运动证据很弱，则该项接近 1；
- 若运动证据明显，则该项接近 0。

#### 2.10.3 原始静止置信度

```text
static_conf_raw[k] = c1[k] * c2[k]
```

采用乘积而不是加权和，意味着任意一项显著不满足静止条件时，最终静止置信度都会被强烈压低。这体现了当前工程较保守的静止判定哲学。

#### 2.10.4 平滑后的静止置信度

当前代码采用 retain 形式平滑：

```text
static_conf[k] = confidence_alpha * static_conf[k-1]
               + (1 - confidence_alpha) * static_conf_raw[k]
```

之后再次限幅：

```text
static_conf[k] = clamp(static_conf[k], 0, 1)
```

### 2.11 学习权重公式

当前工程中学习权重直接定义为平滑后的静止置信度限幅值：

```text
learn_weight[k] = clamp(static_conf[k], 0, 1)
```

因此：

- 静止越可信，学习权重越大；
- 运动越明显，学习权重越小；
- 当前并未额外设计非线性映射或分段函数。

### 2.12 三态运动状态机逻辑

令：

- `state = 0`：moving
- `state = 1`：transition
- `state = 2`：static

当前源码中的切换规则为：

```text
if state == static:
    if static_conf < 0.50:
        state = transition

if state == transition:
    if static_conf >= 0.68:
        state = static
    else if static_conf < 0.12:
        state = moving

if state == moving:
    if static_conf >= 0.28:
        state = transition
```

该结构引入四个滞回阈值：

- `0.12`
- `0.28`
- `0.50`
- `0.68`

其作用是防止在静止/运动边界附近频繁抖动。

### 2.13 学习状态混合因子与有效参数公式

定义状态混合因子 `state_blend[k]`：

```text
if motion_state == static and static_conf >= static_learn_threshold:
    state_blend[k] = static_conf[k]
else if motion_state == transition:
    state_blend[k] = 0.35 * static_conf[k]
else:
    state_blend[k] = 0
```

然后定义有效学习率：

```text
k_eff[k] = k_bias_motion + (k_bias_static - k_bias_motion) * state_blend[k]
```

定义有效限速：

```text
rate_limit_eff[k] = bias_rate_limit_motion
                  + (bias_rate_limit_static - bias_rate_limit_motion) * state_blend[k]
```

需要注意：

- 在 `transition` 状态时，虽然会计算非零 `k_eff`，但当前代码并不允许更新 `bias_target`
- 该状态下主要生效的是 `rate_limit_eff`，即 `bias_online` 对已有目标的跟踪速度

### 2.14 `bias_target` 更新公式

当前工程只在“静止状态且静止置信度超过学习门限”时更新目标零偏：

```text
if motion_state == static and static_conf >= static_learn_threshold:
    bias_target[k] = bias_target[k-1]
                   + k_eff[k] * learn_weight[k] * residual_slow[k] * Δt
else:
    bias_target[k] = bias_target[k-1]
```

然后做限幅：

```text
bias_target[k] = clamp(bias_target[k], -bias_target_max, bias_target_max)
```

该式包含三重抑制机制：

- 状态机门控
- `static_learn_threshold` 门控
- `learn_weight` 与 `residual_slow` 的缓变约束

### 2.15 `bias_online` 限速跟踪公式

在线输出 bias 采用对目标值的限速跟踪：

```text
bias_online[k] = RateLimit(bias_online[k-1],
                           bias_target[k],
                           rate_limit_eff[k] * Δt)
```

展开为：

```text
bias_online[k] = bias_online[k-1]
               + clamp(bias_target[k] - bias_online[k-1],
                       -rate_limit_eff[k] * Δt,
                        rate_limit_eff[k] * Δt)
```

这是当前主算法的关键稳定化结构。其工程意义在于：

- `bias_target` 用于表达“观测器认为应收敛到的偏置”
- `bias_online` 用于表达“真正参与补偿输出的偏置”

二者分离后，即使 `bias_target` 发生较快变化，也不会瞬时打到输出链路上。

### 2.16 最终角速度输出公式

最终补偿后角速度为：

```text
final_gyro[k] = output_lp[k] - bias_online[k]
```

该量就是当前系统真正提供给后级积分和变化角模块的角速度。

### 2.17 相对变化角泄漏积分公式

`relativeAngle.c` 中定义泄漏系数：

```text
leak = return_tau_sec / (return_tau_sec + Δt)
```

然后对 X/Y 轴分别更新：

```text
angle_state_x[k] = leak * angle_state_x[k-1] + gyro_x[k] * Δt
angle_state_y[k] = leak * angle_state_y[k-1] + gyro_y[k] * Δt
```

其中 `gyro_x[k]`、`gyro_y[k]` 为补偿后的角速度。

该公式本质上是带遗忘因子的积分器。若后续输入角速度持续为零，则状态会按指数规律衰减回零，而不是像普通积分那样无限保持。

### 2.18 相对变化角输出限幅公式

```text
angle_x[k] = clamp(angle_state_x[k], -angle_limit_x, angle_limit_x)
angle_y[k] = clamp(angle_state_y[k], -angle_limit_y, angle_limit_y)
```

该限幅用于抑制异常值和长期运动导致的内部状态过大。

### 2.19 预测角公式

基于当前相对变化角和角速度，计算前视预测角：

```text
angle_pred_x[k] = angle_x[k] + gyro_x[k] * predict_time_sec
angle_pred_y[k] = angle_y[k] + gyro_y[k] * predict_time_sec
```

再做限幅：

```text
angle_pred_x[k] = clamp(angle_pred_x[k], -angle_limit_x, angle_limit_x)
angle_pred_y[k] = clamp(angle_pred_y[k], -angle_limit_y, angle_limit_y)
```

该输出可理解为对未来短时间窗口的角度趋势外推，用于补偿链路延迟。

### 2.20 累计角积分公式

`IMU_HAL.c` 中累计角链路采用梯形积分：

```text
GyroAngleX[k] = GyroAngleX[k-1] + (gyro_x[k] + gyro_x[k-1]) * Δt / 2
GyroAngleY[k] = GyroAngleY[k-1] + (gyro_y[k] + gyro_y[k-1]) * Δt / 2
```

其中 `gyro_x[k]`、`gyro_y[k]` 已经是经过在线补偿后的角速度。

积分后再做角度回绕：

```text
while angle > 180: angle -= 360
while angle < -180: angle += 360
```

这条链路与 `relativeAngle.c` 的泄漏积分链路在数学意义上明确不同。

---

## 3. 关键参数的物理意义和作用机制

### 3.1 固定零偏与温漂参数

#### 3.1.1 `fixed_zero_bias`

- 物理意义：固定零偏补偿值，单位 `deg/s`
- 作用：在线学习前先扣除确定性偏置
- 过大现象：原始角速度被过补偿，`detect_lp` 可能长时间反向偏移，在线观测器需要反向学习修正
- 过小现象：残余偏置过大，在线观测器收敛负担增加

如果 `fixed_zero_bias` 误差已经接近或超过 `bias_target_max`，则在线部分可能无法完全补回。

#### 3.1.2 `temp_b0 / temp_b1 / temp_ref`

- `temp_ref`：温漂模型参考温度
- `temp_b0`：参考温度处补偿值
- `temp_b1`：温度斜率，单位 `deg/s/°C`

调节影响：

- `temp_b1` 过小：温漂未被前馈消除，剩余温漂全部落入在线观测器
- `temp_b1` 过大：温度变化会被误认为 bias，造成输出直接偏移
- `temp_ref` 设置不合理：模型展开中心偏离标定工况，会降低近似精度

### 3.2 滤波参数

#### 3.2.1 `out_alpha`

- 物理意义：输出支路一阶低通更新系数
- 当前 100 Hz、`tau = 8 ms` 时约为 `0.5556`
- 作用：平衡输出平滑性与实时性

调节趋势：

- 过大：噪声透传多，`final_gyro` 更抖
- 过小：输出迟缓，积分角响应钝化

#### 3.2.2 `det_alpha`

- 物理意义：检测支路低通更新系数
- 当前约为 `0.1000`
- 作用：提取稳健低频 bias 证据

调节趋势：

- 过大：检测链过快，真实运动更容易污染 bias 观测
- 过小：静止证据建立过慢，进入可学习状态迟缓

#### 3.2.3 `hp_alpha`

- 物理意义：检测高通 retain 系数
- 当前约为 `0.9697`
- 作用：提取运动分量

调节趋势：

- 过大：高通记忆太长，运动痕迹衰减慢，恢复静止变慢
- 过小：高通过于短促，对持续运动和振动的表征变弱

#### 3.2.4 `motion_alpha`

- 物理意义：运动能量平滑更新系数
- 当前约为 `0.0800`
- 作用：将 `hp_motion` 平滑为持续运动证据

调节趋势：

- 过大：`motion_energy` 跟得太快，与 `hp_motion` 区分度下降
- 过小：对持续运动的记忆太弱

#### 3.2.5 `confidence_alpha`

- 物理意义：静止置信度 retain 系数
- 当前 X 轴约 `0.8413`，Y 轴约 `0.8795`
- 作用：平滑 `static_conf_raw`

调节趋势：

- 过大：状态切换滞后，进入或退出静止都偏慢
- 过小：状态机在边界附近易抖动

#### 3.2.6 `residual_slow_alpha`

- 物理意义：慢残差更新系数
- 当前约为 `0.0500`
- 作用：提取低频偏置证据

调节趋势：

- 过大：短时扰动更容易进入学习通道
- 过小：bias 学习过慢

### 3.3 静止阈值参数

#### 3.3.1 `stationary_gyro_thresh`

- 物理意义：低频角速度静止阈值，单位 `deg/s`
- 作用：约束 `|detect_lp|`

调节趋势：

- 过大：小幅真实运动也可能被视为静止
- 过小：系统很难判定为静止，bias 难以学习

#### 3.3.2 `stationary_motion_thresh`

- 物理意义：运动证据阈值，单位 `deg/s`
- 作用：约束 `motion_metric`

调节趋势：

- 过大：运动抑制变弱，易误学
- 过小：有轻微振动时也无法进入静止学习

#### 3.3.3 `stationary_hp_thresh`

当前实现中该参数仅为兼容字段，初始化后等同于 `stationary_motion_thresh`。从当前主算法角度，应将其视为历史兼容别名，而不是独立主调参数。

### 3.4 学习门控与观测器参数

#### 3.4.1 `static_learn_threshold`

- 物理意义：静止置信度学习门限
- 作用：即使 `motion_state` 已进入 `static`，仍需 `static_conf >= threshold` 才允许更新 `bias_target`

调节趋势：

- 过大：系统进入静止后仍迟迟不学习
- 过小：边界静止条件下过早开始学习

#### 3.4.2 `k_bias_static / k_bias_motion`

- `k_bias_static`：静止时学习率
- `k_bias_motion`：运动时学习率下限

当前实现要求：

- `k_bias_motion > 0`
- `k_bias_motion <= k_bias_static`

调节趋势：

- `k_bias_static` 过大：静止收敛快，但一旦误触发学习，目标偏置变化过猛
- `k_bias_static` 过小：静止学习太慢
- `k_bias_motion` 过大：运动状态下也会显著学习，易把运动量误吸收到 bias
- `k_bias_motion` 过小：边界状态下几乎完全冻结

#### 3.4.3 `bias_rate_limit_static / bias_rate_limit_motion`

- `bias_rate_limit_static`：静止时 `bias_online` 的最大变化率，单位 `deg/s^2`
- `bias_rate_limit_motion`：运动时 `bias_online` 的最大变化率

当前实现要求：

- `bias_rate_limit_motion > 0`
- `bias_rate_limit_motion <= bias_rate_limit_static`

调节趋势：

- 静止限速过大：补偿输出变化过快，容易把目标侧抖动传到输出
- 静止限速过小：虽已学到目标 bias，但输出补偿迟迟跟不上
- 运动限速过大：真实运动更容易被 `bias_online` 跟踪
- 运动限速过小：状态切换后输出恢复慢

#### 3.4.4 `bias_target_max`

- 物理意义：目标零偏限幅
- 作用：防止观测器异常漂移

调节趋势：

- 过小：在线观测能力被人为截断
- 过大：异常工况下保护减弱

### 3.5 相对变化角参数

#### 3.5.1 `return_tau_sec`

- 物理意义：相对变化角回零时间常数
- 作用：决定泄漏积分的记忆长度

调节趋势：

- 过大：越来越接近普通积分，回零慢
- 过小：记忆太短，变化角过于“瞬时化”

#### 3.5.2 `predict_time_sec`

- 物理意义：预测角前视时间
- 作用：生成未来短时间角度外推量

调节趋势：

- 过大：预测超前过多，容易出现过冲
- 过小：预测补偿意义不足

#### 3.5.3 `angle_limit_x / angle_limit_y`

- 物理意义：变化角输出限幅
- 作用：抑制状态无界增长和异常外推

调节趋势：

- 过大：异常值保护减弱
- 过小：正常动态下输出过早饱和

### 3.6 参数间耦合关系

当前系统参数不是互相独立的，存在明显耦合：

- `det_alpha + hp_alpha + motion_alpha` 决定运动证据的时域特性
- `stationary_gyro_thresh + stationary_motion_thresh + confidence_alpha` 决定静止判定宽严与平滑程度
- `static_learn_threshold + motion_state hysteresis` 决定何时允许 `bias_target` 真正学习
- `k_bias_static + residual_slow_alpha` 决定目标 bias 的收敛速度
- `bias_rate_limit_static + bias_rate_limit_motion` 决定目标到输出的传递速度
- `out_alpha` 与 `bias_online` 的动态共同决定 `final_gyro` 的噪声与延迟

因此，调参应遵循“先判据、后学习、再输出”的顺序，而不宜孤立地只调一个参数。

---

## 4. 算法的状态变量定义和更新流程

### 4.1 `ZeroDriftComp_t` 状态变量定义

| 状态变量 | 定义 | 单位 | 初始化方式 | 对最终输出的作用 |
|---|---|---|---|---|
| `output_lp` | 输出支路低通状态 | `deg/s` | 首样本置为当前输入 | 直接构成 `final_gyro` 的基底 |
| `detect_lp` | 检测支路低通状态 | `deg/s` | 首样本置为当前输入 | 用于残差与静止判定 |
| `detect_hp` | 检测支路高通状态 | `deg/s` | 0 | 用于提取运动分量 |
| `last_detect_input` | 上一拍检测输入 | `deg/s` | 首样本置为当前输入 | 供高通更新使用 |
| `hp_motion` | 高通绝对值 | `deg/s` | 0 | 表征瞬时运动强度 |
| `motion_energy` | 高频运动能量平滑量 | `deg/s` | 0 | 表征持续运动强度 |
| `residual` | 检测链与在线 bias 的差值 | `deg/s` | 0 | 是 bias 观测的原始误差 |
| `residual_slow` | 慢残差 | `deg/s` | 0 | 参与 `bias_target` 学习 |
| `first_integral` | 残差一次泄漏积分 | `deg` | 0 | 当前仅调试观测 |
| `static_conf_raw` | 原始静止置信度 | 无量纲 | 0 | 未平滑静止证据 |
| `static_conf` | 平滑后的静止置信度 | 无量纲 | 0 | 状态机与学习权重核心输入 |
| `learn_weight` | 学习权重 | 无量纲 | 0 | 决定学习强弱 |
| `motion_state` | 运动状态机状态 | 枚举 | 0 | 决定是否允许学习与跟踪速度 |
| `temp_bias` | 温度补偿量 | `deg/s` | 0 | 参与前馈预补偿 |
| `bias_target` | 目标零偏 | `deg/s` | 0 | 表示观测器的目标收敛值 |
| `bias_online` | 在线参与补偿的零偏 | `deg/s` | 0 | 直接参与 `final_gyro` 计算 |
| `k_eff` | 当前有效学习率 | 无量纲 | 0 | 调试量，反映当前学习强度 |
| `rate_limit_eff` | 当前有效限速 | `deg/s^2` | 0 | 调试量，反映当前输出跟踪速度 |
| `final_gyro` | 最终输出角速度 | `deg/s` | 0 | 最终结果 |
| `last_dt` | 最近一次有效采样周期 | `s` | `config.dt` | 保留运行期采样信息 |
| `has_first_sample` | 首样本标志 | 标志位 | 0 | 控制滤波状态初始化 |

### 4.2 `RelativeAngleState_t` 状态变量定义

| 状态变量 | 定义 | 单位 | 初始化方式 | 对最终输出的作用 |
|---|---|---|---|---|
| `angle_state_x` | X 轴泄漏积分内部状态 | `deg` | 0 | 形成 `angle_x` |
| `angle_state_y` | Y 轴泄漏积分内部状态 | `deg` | 0 | 形成 `angle_y` |
| `output.angle_x` | X 轴相对变化角输出 | `deg` | 0 | 对外给出短时变化角 |
| `output.angle_y` | Y 轴相对变化角输出 | `deg` | 0 | 对外给出短时变化角 |
| `output.angle_pred_x` | X 轴预测角输出 | `deg` | 0 | 对外给出前视角 |
| `output.angle_pred_y` | Y 轴预测角输出 | `deg` | 0 | 对外给出前视角 |

### 4.3 单周期状态更新顺序

以下顺序严格对应当前 `ZeroDriftComp_UpdateEx()` 的执行路径。

#### 步骤 1：采样周期合法化

```text
sample_dt = GetDt(dt, config.dt)
last_dt = sample_dt
```

若输入 `dt` 非法，则回退到配置值或默认值。

#### 步骤 2：固定零偏和温度前馈补偿

```text
gyro_after_fixed = raw_gyro - fixed_zero_bias
temp_bias = TempBias(temperature)
gyro_after_temp = gyro_after_fixed - temp_bias
```

#### 步骤 3：首样本初始化

若 `has_first_sample == 0`，则：

```text
output_lp = gyro_after_temp
detect_lp = gyro_after_temp
detect_hp = 0
last_detect_input = gyro_after_temp
residual = 0
residual_slow = 0
has_first_sample = 1
```

此举用于避免滤波器从 0 启动造成长时间充电过程。

#### 步骤 4：输出支路更新

```text
output_lp += out_alpha * (gyro_after_temp - output_lp)
```

#### 步骤 5：检测支路更新

```text
detect_lp += det_alpha * (gyro_after_temp - detect_lp)
detect_hp = hp_alpha * (detect_hp + gyro_after_temp - last_detect_input)
last_detect_input = gyro_after_temp
hp_motion = abs(detect_hp)
motion_energy += motion_alpha * (hp_motion - motion_energy)
```

#### 步骤 6：残差与一次积分更新

```text
residual = detect_lp - bias_online
first_integral = first_integral * integral1_decay + residual * sample_dt
first_integral = clamp(first_integral, -integral1_max, integral1_max)
```

#### 步骤 7：静止置信度更新

```text
motion_metric = max(hp_motion, motion_energy)
static_conf_raw = ComputeStaticConf(detect_lp, motion_metric)
static_conf = confidence_alpha * static_conf + (1 - confidence_alpha) * static_conf_raw
static_conf = clamp(static_conf, 0, 1)
learn_weight = clamp(static_conf, 0, 1)
```

#### 步骤 8：状态机更新

```text
UpdateMotionState(static_conf)
```

#### 步骤 9：偏置观测器更新

```text
residual_slow += residual_slow_alpha * (residual - residual_slow)
计算 state_blend
计算 k_eff
若满足静止学习条件，则更新 bias_target
计算 rate_limit_eff
bias_online = RateLimit(bias_online, bias_target, rate_limit_eff * sample_dt)
```

#### 步骤 10：最终输出

```text
final_gyro = output_lp - bias_online
```

### 4.4 单周期状态更新时序表

| 时序序号 | 状态/变量 | 更新前依赖 | 更新结果 |
|---|---|---|---|
| 1 | `sample_dt` | `dt`, `config.dt` | 当前周期有效采样周期 |
| 2 | `temp_bias` | `temperature`, `temp_b0`, `temp_b1`, `temp_ref` | 当前温度前馈补偿量 |
| 3 | `output_lp` | `gyro_after_temp`, 上一拍 `output_lp` | 输出支路低通状态 |
| 4 | `detect_lp` | `gyro_after_temp`, 上一拍 `detect_lp` | 检测低通状态 |
| 5 | `detect_hp` | 上一拍 `detect_hp`, `gyro_after_temp`, `last_detect_input` | 检测高通状态 |
| 6 | `hp_motion` | `detect_hp` | 瞬时高频运动强度 |
| 7 | `motion_energy` | `hp_motion`, 上一拍 `motion_energy` | 平滑运动能量 |
| 8 | `residual` | `detect_lp`, 上一拍 `bias_online` | 当前偏置误差 |
| 9 | `first_integral` | 上一拍 `first_integral`, `residual` | 调试积分观察量 |
| 10 | `static_conf_raw` | `detect_lp`, `motion_metric` | 原始静止置信度 |
| 11 | `static_conf` | 上一拍 `static_conf`, `static_conf_raw` | 平滑静止置信度 |
| 12 | `learn_weight` | `static_conf` | 当前学习权重 |
| 13 | `motion_state` | `static_conf`, 上一拍状态 | 运动状态标签 |
| 14 | `residual_slow` | `residual`, 上一拍 `residual_slow` | 慢残差证据 |
| 15 | `bias_target` | `residual_slow`, `learn_weight`, `motion_state` | 目标零偏 |
| 16 | `bias_online` | `bias_target`, 上一拍 `bias_online`, `rate_limit_eff` | 输出补偿 bias |
| 17 | `final_gyro` | `output_lp`, `bias_online` | 最终补偿后角速度 |

### 4.5 初始化方式对系统行为的影响

当前实现的初始化方式有两个重要工程特征：

- `fixed_zero_bias` 通过 `ZeroDriftComp_Init()` 注入，但 `bias_target`、`bias_online` 初值仍为 0
- 首样本时 `output_lp` 与 `detect_lp` 直接对齐输入，而不是从 0 充电

这意味着当前系统将固定 bias 视为前级确定性补偿，而将在线观测器明确限定为“剩余 bias 的学习器”。

---

## 5. 各个滤波器的时间常数与滤波系数之间的转换关系

### 5.1 `zeroDriftProfile.c` 的设计定位

`zeroDriftProfile.c` 的核心作用，是把更具有物理意义、便于调试和迁移的高层参数：

- 采样周期 `dt`
- 各级滤波时间常数 `tau`
- 噪声标准差 `noise_std`
- 阈值缩放系数 `k`

自动转换为 `doubleIntegral.c` 直接消费的底层参数：

- `out_lp_alpha`
- `det_lp_alpha`
- `hp_alpha`
- `motion_energy_alpha`
- `confidence_alpha`
- `residual_slow_alpha`
- `stationary_gyro_thresh`
- `stationary_motion_thresh`

### 5.2 update-alpha 形式

对于一阶低通的更新形式：

```text
y[k] = y[k-1] + alpha * (x[k] - y[k-1])
```

其时间常数与系数关系为：

```text
alpha = dt / (tau + dt)
```

该形式在本工程中用于：

- `out_lp_alpha`
- `det_lp_alpha`
- `motion_energy_alpha`
- `residual_slow_alpha`

这类状态更新的共同特点是：

- 新输入以增量形式注入
- `alpha` 越大，更新越快
- `alpha` 越小，滤波越慢

### 5.3 retain 形式

对于保持型更新形式：

```text
y[k] = retain * y[k-1] + (1 - retain) * x[k]
```

其时间常数与系数关系为：

```text
retain = tau / (tau + dt)
```

该形式在本工程中用于：

- `confidence_alpha`
- `hp_alpha`

其中：

- `confidence_alpha` 直接以 retain 形式实现平滑
- `hp_alpha` 虽然用于高通表达式，但本质仍是 retain 系数

### 5.4 当前工程中两类形式的适用对象

| 形式 | 转换公式 | 适用状态更新 | 当前参数 |
|---|---|---|---|
| update-alpha | `alpha = dt / (tau + dt)` | `y += alpha * (x - y)` | `out_lp_alpha`、`det_lp_alpha`、`motion_energy_alpha`、`residual_slow_alpha` |
| retain | `retain = tau / (tau + dt)` | `y = retain * y + (1-retain) * x` 或其等价形式 | `confidence_alpha`、`hp_alpha` |

### 5.5 当前 100 Hz 下的换算结果

当前系统采样频率为 `100 Hz`，故：

```text
dt = 0.01 s
```

根据 `main.c` 中的时间常数配置，换算结果如下：

| 参数 | 时间常数 | 公式形式 | 当前值 |
|---|---|---|---|
| `out_lp_alpha` | `0.008 s` | `dt / (tau + dt)` | `0.555556` |
| `det_lp_alpha` | `0.090 s` | `dt / (tau + dt)` | `0.100000` |
| `hp_alpha` | `0.320 s` | `tau / (tau + dt)` | `0.969697` |
| `motion_energy_alpha` | `0.115 s` | `dt / (tau + dt)` | `0.080000` |
| `confidence_alpha` X | `0.053 s` | `tau / (tau + dt)` | `0.841270` |
| `confidence_alpha` Y | `0.073 s` | `tau / (tau + dt)` | `0.879518` |
| `residual_slow_alpha` | `0.190 s` | `dt / (tau + dt)` | `0.050000` |

### 5.6 为什么采用“高层用 tau、底层用 alpha”

这种设计具有显著工程优势。

#### 5.6.1 便于采样率变化时保持动态一致性

若系统采样率发生变化，只需要修改 `profile.dt`，即可自动重新换算底层系数。这样不同采样率下的离散实现仍能近似保持相同的连续时间响应特性。

#### 5.6.2 便于算法移植

对算法工程师而言，`90 ms 检测低通`、`320 ms 高通时间常数` 比纯离散系数更容易理解和迁移。移植到其他 MCU 或传感器平台时，高层参数更具可重用性。

#### 5.6.3 便于维护与专利表达

`tau` 更接近物理和控制语义，更适合：

- 写技术说明书
- 做调参讨论
- 做专利交底

而底层 `alpha/retain` 则更适合直接执行。

### 5.7 `tau` 变化对滤波器动态响应的影响

对于 update-alpha 形式：

- `tau` 变大，`alpha` 变小，滤波更慢、更稳
- `tau` 变小，`alpha` 变大，滤波更快、更敏感

对于 retain 形式：

- `tau` 变大，`retain` 更接近 1，记忆更长
- `tau` 变小，`retain` 更接近 0，遗忘更快

在本项目中，通常遵循以下层次关系：

- 输出支路时间常数最小，优先实时性
- 检测支路时间常数更大，优先稳健性
- 慢残差时间常数更大，优先学习稳定性

---

## 6. 静止阈值与噪声标准差之间的关联公式

### 6.1 启动静止校准中的统计量来源

`gyroStartupCalib.c` 通过启动阶段静止采样估计：

- `bias_mean`
- `gyro_noise_std`
- `motion_noise_std`

其中，均值与方差统计采用 Welford 在线算法。

设第 `i` 个静止样本角速度为 `g_i`，则：

```text
bias_mean = (1 / N) * Σ g_i
```

原始角速度样本方差：

```text
gyro_var = m2 / (N - 1)
```

原始角速度噪声标准差：

```text
gyro_noise_std = max(sqrt(gyro_var), min_noise_std)
```

设相邻样本变化量为：

```text
d_i = g_i - g_(i-1)
```

则差分方差为：

```text
motion_var = delta_m2 / (N_delta - 1)
```

差分噪声标准差为：

```text
motion_noise_std = max(sqrt(motion_var), min_noise_std)
```

从物理意义上看：

- `gyro_noise_std` 表示静止时原始角速度抖动幅度
- `motion_noise_std` 表示静止时相邻样本变化的快变噪声水平

### 6.2 启动静止样本的有效性条件

当前启动校准器通过以下条件抑制非静止样本进入统计：

若满足：

```text
|gyro_deg_s| > max_abs_gyro
```

或：

```text
|gyro_deg_s - prev_sample| > max_abs_delta
```

则判定当前发生运动；若 `reset_on_motion = 1`，则清空累计统计重新开始。

最终结果有效的条件为：

```text
sample_count >= sample_target
and
|bias_mean| <= max_abs_bias
```

### 6.3 噪声画像到静止阈值的映射

`ZeroDriftProfile_Apply()` 中的静止阈值采用噪声画像驱动方式生成。

#### 6.3.1 陀螺仪低频静止阈值

```text
stationary_gyro_thresh = max(k_gyro * gyro_noise_std,
                             stationary_gyro_min)
```

#### 6.3.2 运动证据静止阈值

```text
stationary_motion_thresh = max(k_motion * motion_noise_std,
                               stationary_motion_min)
```

在当前工程中：

```text
stationary_hp_thresh = stationary_motion_thresh
```

即 `stationary_hp_thresh` 只是兼容性映射字段。

### 6.4 当前默认参数下的阈值

在启动校准关闭或无效时，`main.c` 中默认画像参数为：

- `gyro_noise_std = 0.20 deg/s`
- `motion_noise_std = 0.03 deg/s`（X 轴）
- `motion_noise_std = 0.04 deg/s`（Y 轴）
- `k_gyro = 5.0`
- `k_motion = 4.0`
- `stationary_gyro_min = 0.60`
- `stationary_motion_min = 0.05`

据此：

```text
stationary_gyro_thresh = max(5.0 * 0.20, 0.60) = 1.00
```

```text
stationary_motion_thresh_x = max(4.0 * 0.03, 0.05) = 0.12
```

```text
stationary_motion_thresh_y = max(4.0 * 0.04, 0.05) = 0.16
```

### 6.5 噪声画像驱动阈值设置的意义

这种设计相比固定手工阈值具有以下优势：

- 对不同个体传感器的噪声水平具有自适应能力
- 对不同安装工况、不同机械振动底噪有更好的兼容性
- 启动越安静，后续阈值可越紧，静止判据越敏锐
- 启动噪声越大，阈值自动放宽，避免系统长期无法进入静止学习

### 6.6 相比固定阈值的局限性

其局限性也应明确：

- 启动校准若处于有轻微振动环境，噪声标准差会被抬高，导致后续阈值偏宽
- `motion_noise_std` 基于样本差分，而在线运动判据基于高通与能量平滑，二者统计口径并非完全同构
- 若采样率和高通时间常数变化较大，`k_motion` 可能需要重新标定

因此，噪声画像驱动阈值是一种更合理的初始自适应策略，但不意味着阈值参数永远无需工程校正。

---

## 7. `IMU_HAL.c` 在主算法链中的作用

### 7.1 原始数据读取

`IMU_Get_GyroAccData_Default()` 连续读取 MPU6050 的 14 字节数据，解析得到：

- `acc_x`
- `acc_y`
- `acc_z`
- `temp`
- `gyro_x`
- `gyro_y`
- `gyro_z`

每一项都先减去 `Base_data` 中的基线值：

```text
gyro_raw_x = reg_gyro_x - Base_data.gyro_x
gyro_raw_y = reg_gyro_y - Base_data.gyro_y
gyro_raw_z = reg_gyro_z - Base_data.gyro_z
```

### 7.2 物理量换算

`IMU_EX_AccGyroData_Default()` 将数字量换算为物理量。

对于陀螺仪：

```text
gyro_scale_factor = 2 * gyro_scale_max / (2 ^ GYRO_ADC_Bit)
gyro_x = gyro_scale_factor * gyro_raw_x
gyro_y = gyro_scale_factor * gyro_raw_y
gyro_z = gyro_scale_factor * gyro_raw_z
```

在当前工程中：

- `GYRO_ADC_Bit = 16`
- `gyro_scale_max = 500`

因此：

```text
gyro_scale_factor = 1000 / 65536 ≈ 0.015258789 deg/s per LSB
```

这一步为后续零漂补偿提供了以 `deg/s` 为单位的物理输入。

### 7.3 温度换算

`main.c` 中使用 MPU6050 标准公式：

```text
imu_temp_c = temp_raw / 340 + 36.53
```

该温度值直接送入 `ZeroDriftComp_UpdateEx()`，为温漂前馈提供输入。

### 7.4 补偿后角速度的后级累计角链路

`IMU_Calculate_Angle_From_Gyro()` 接收的 `GyroAData.gyro_x/y` 已经被 `ZeroDriftComp_UpdateEx()` 覆写为补偿后角速度。该函数随后执行梯形积分：

```text
GyroAngleX += (gyro_x + prev_gyro_x) * dt / 2
GyroAngleY += (gyro_y + prev_gyro_y) * dt / 2
```

这意味着：

- 当前累计角链路已经建立在 `final_gyro` 基础上
- 在线零漂补偿的直接受益对象是累计角漂移性能

### 7.5 本模块与主零漂算法的接口边界

`IMU_HAL.c` 在主算法链中的边界应理解为：

- 它负责提供正确单位的角速度和温度
- 它不参与当前主补偿算法的 bias 学习逻辑
- 它负责把补偿后的角速度继续送往累计角链路

换言之，`IMU_HAL.c` 是主算法的前后级支撑模块，而不是零漂学习器本身。

---

## 8. 当前工程默认配置与实际启用说明

### 8.1 默认启动校准开关

当前源码中：

```text
USE_GYRO_STARTUP_CALIB = 0
```

这意味着默认固件启动后：

- 不执行 `RunGyroStartupCalibration()`
- 固定 bias 使用：
  - `MANUAL_FIXED_BIAS_X = -4.56`
  - `MANUAL_FIXED_BIAS_Y = 0.137`
- `ZeroDriftProfile` 中的默认噪声画像不被启动校准结果覆盖

### 8.2 这不改变主算法设计主线

虽然默认编译选项下启动校准未开启，但从算法系统设计上看，完整主线仍然是：

```text
启动静止校准
    -> 参数画像回填
    -> ZeroDriftProfile 映射
    -> ZeroDriftComp 在线学习
    -> 角度输出
```

因此，在技术说明或专利交底中，应将启动静止校准视为当前主链路的前端可选增强环节，而不是视为完全独立、无关的旁路模块。

---

## A. 算法核心创新点提炼

### A.1 相比简单固定 bias 补偿的改进点

传统固定 bias 补偿通常只做：

```text
gyro_out = gyro_raw - bias_const
```

其缺点在于：

- 无法跟踪运行期慢漂
- 环境温度变化后补偿失效
- 个体差异和时变特性无法覆盖

当前算法的改进在于：

- 将固定零偏补偿、温度前馈补偿和在线残余零漂学习串联
- 运行期持续估计剩余慢漂
- 将在线学习对象限制为“固定项之后的剩余 bias”

这使得系统从“静态补偿”升级为“分层补偿”。

### A.2 相比简单单低通补偿的改进点

简单低通 bias 补偿常见形式为：

```text
bias = LPF(gyro)
gyro_out = gyro - bias
```

其主要风险在于：

- 运动时真实角速度也会进入低通 bias
- 输出与检测共用同一路径，实时性与稳健性冲突

当前算法的改进在于：

- 采用输出支路与检测支路分离的双支路结构
- 输出支路负责低延迟输出
- 检测支路负责稳健学习判定

这一结构使系统能够同时兼顾实时性和抗误学习能力。

### A.3 相比简单高通/低通补偿的改进点

简单高通/低通组合通常只依赖滤波器本身区分低频和高频，缺点是：

- 缺乏显式静止可信度量化
- 缺乏状态机滞回
- 缺乏目标值与输出值分离

当前算法的改进体现在：

- 引入 `static_conf_raw` 和 `static_conf`，显式量化静止可信度
- 引入三态机与滞回阈值，避免边界抖动
- 引入 `static_learn_threshold`，使“进入静止状态”和“允许学习”两个条件解耦
- 引入 `bias_target` 与 `bias_online` 分离结构，并对 `bias_online` 做变化率限制

因此，当前方案不是单纯滤波器叠加，而是“滤波 + 置信度 + 状态机 + 双层 bias 观测”的复合结构。

### A.4 适合专利交底的技术表达

可将本方案的核心技术点概括为：

1. 一种面向陀螺仪零漂抑制的双支路在线补偿方法，其中输出支路用于生成低延迟补偿角速度，检测支路用于提取低频零偏证据和高频运动证据，二者功能分离。
2. 一种基于低频角速度约束和运动能量约束的静止置信度构造方法，通过双因子乘积得到原始静止置信度，并进一步平滑形成静止学习门控量。
3. 一种包含运动态、过渡态、静止态的多阈值滞回状态机，用于提高静止判定和在线学习的稳定性。
4. 一种将目标零偏 `bias_target` 与在线输出零偏 `bias_online` 分离的零偏观测器，其中目标零偏仅在高静止置信度条件下更新，在线输出零偏通过变化率限制跟踪目标零偏，以提高输出连续性。
5. 一种由启动静止噪声统计驱动的阈值自适应设置方法，通过启动阶段估计原始角速度噪声标准差与样本变化噪声标准差，实现静止阈值随传感器噪声画像自动缩放。

---

## B. 建议插图/流程图清单

### B.1 系统总流程图

建议内容：

- MPU6050 原始读取
- IMU_HAL 物理量换算
- 启动静止校准
- ZeroDriftProfile 参数映射
- ZeroDriftComp 在线补偿
- 累计角链路
- 相对变化角链路

### B.2 `doubleIntegral` 内部流程图

建议内容：

- 固定零偏补偿
- 温度前馈补偿
- 输出支路低通
- 检测支路低通
- 高通与运动能量
- 静止置信度计算
- 状态机更新
- `bias_target` 更新
- `bias_online` 限速跟踪
- `final_gyro` 输出

### B.3 状态机切换图

建议内容：

- `moving`
- `transition`
- `static`
- 阈值 `0.12 / 0.28 / 0.50 / 0.68`
- 单独标注 `static_learn_threshold = 0.60` 不等同于状态切换阈值

### B.4 双支路滤波结构图

建议内容：

- 左支路：`g -> output_lp -> final_gyro`
- 右支路：`g -> detect_lp -> residual`
- 右支路附属：`g -> detect_hp -> hp_motion -> motion_energy`
- 中央：`static_conf -> state machine -> bias_target -> bias_online`

### B.5 `tau` 到 `alpha` 转换示意图

建议内容：

- `alpha = dt / (tau + dt)`
- `retain = tau / (tau + dt)`
- 标注 update-alpha 与 retain 的适用场景

### B.6 启动静止校准统计图

建议内容：

- 样本输入
- 运动检测与重置
- Welford 均值/方差统计
- 输出 `bias_mean / gyro_noise_std / motion_noise_std`
- 回填至 `ZeroDriftProfile`

### B.7 阈值生成关系图

建议内容：

- `gyro_noise_std -> k_gyro -> stationary_gyro_thresh`
- `motion_noise_std -> k_motion -> stationary_motion_thresh`
- 最小值保护 `stationary_gyro_min / stationary_motion_min`

### B.8 双角度链路对比图

建议内容：

- `final_gyro -> IMU_Calculate_Angle_From_Gyro()`：长期累计角
- `final_gyro -> RelativeAngle_Update()`：短时相对变化角与预测角
- 清晰标出“持续积分”与“泄漏积分”的区别

---

## 结语

当前工程的零漂补偿主算法不是单纯的固定偏置扣除，也不是简单的单级高通或低通补偿，而是一套由启动静止校准、参数画像映射、双支路滤波、静止置信度、三态机和双层 bias 观测器共同构成的在线零漂补偿框架。其关键价值在于：

- 让零偏学习尽可能发生在可信静止条件下；
- 让运动状态下的误学习尽可能受到抑制；
- 让最终输出角速度既连续又可用于稳定积分；
- 让高层参数具备物理语义，便于调试、移植和专利表达。

这也是当前项目中“启动静止校准 + 参数画像映射 + 在线零漂补偿 + 角度输出”这一主线设计的核心意义。
