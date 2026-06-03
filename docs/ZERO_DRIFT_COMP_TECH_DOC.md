# STM32 陀螺零漂补偿算法技术文档

## 1. 文档范围

本文档仅描述当前工程中的零漂补偿实现，内容覆盖三部分：

- 完整逻辑：数据从输入到输出的全链路处理。
- 设计思路：各模块为什么这样设计、解决什么问题。
- 实现方式：`doubleIntegral.h/.c` 与 `main.c` 中的落地方法。

代码位置：

- `IMU/Inc/doubleIntegral.h`
- `IMU/Src/doubleIntegral.c`
- `Core/Src/main.c`

---

## 2. 总体设计目标

算法围绕以下工程目标设计：

1. 静止状态下快速收敛零漂。
2. 微动态/轻运动状态下持续慢速学习，不完全冻结。
3. 明显运动状态下严格抑制误学风险。
4. 不使用加速度计，不引入动态内存，适配 STM32 裸机/HAL。
5. 在实时性可控前提下，尽量降低纯陀螺积分角度误差。

---

## 3. 完整逻辑链路

当前框架：

**固定偏置 + 温漂前馈 + 双支路滤波 + 软门控在线 bias 观测器 + 角度域慢漂辅助证据**

每个采样周期（`dt`）按以下顺序执行：

1. 读取输入：`raw_gyro`, `temperature`, `dt`
2. 固定偏置补偿
   - `gyro_after_fixed = raw_gyro - fixed_zero_bias`
3. 温漂前馈补偿
   - `temp_bias = temp_b0 + temp_b1 * (temperature - temp_ref)`（温漂使能时）
   - `gyro_after_temp = gyro_after_fixed - temp_bias`
4. 双支路滤波
   - 输出链低通：得到 `output_lp`
   - 检测链低通 + 高通：得到 `detect_lp`, `detect_hp`, `hp_motion`, `motion_energy`
5. 残差与一次积分
   - `residual = detect_lp - bias_online`
   - `first_integral = leak(first_integral) + residual * dt`（带限幅）
6. 软门控
   - 计算 `confidence_static_raw`
   - 平滑得到 `confidence_static`
   - 计算 `confidence_bias_update`（含最小学习底座）
7. 在线 bias 观测器
   - 提取慢分量：`residual_slow = LPF(residual)`
   - 计算动态学习率：`k_eff`
   - 更新 `bias_target`
8. 动态限速输出
   - 基于 `confidence_static` 计算 `rate_limit_eff`
   - `bias_online = RateLimit(bias_online, bias_target, rate_limit_eff * dt)`
9. 输出补偿角速度
   - `final_gyro = output_lp - bias_online`
10. 更新角度域慢漂辅助观测
   - `angle_est += final_gyro * dt`（限幅）
   - `angle_drift_metric = angle_est - angle_drift_fast`
11. 写入调试量，供上位机观测

## 3.1 原理流程图

```mermaid
flowchart TD
    A["raw_gyro"] --> B["固定偏置补偿<br/>raw - fixed_zero_bias"]
    T["temperature"] --> C["温漂前馈<br/>temp_bias(T)"]
    B --> D["gyro_after_fixed"]
    D --> E["gyro_after_temp = gyro_after_fixed - temp_bias"]
    C --> E

    E --> F["输出链低通<br/>output_lp"]
    E --> G["检测链低通+高通<br/>detect_lp / hp_motion / motion_energy"]

    G --> H["residual = detect_lp - bias_online"]
    H --> I["first_integral（泄漏积分+限幅）"]
    G --> J["confidence_static_raw"]
    I --> J
    J --> K["confidence_static（平滑）"]
    K --> L["confidence_bias_update<br/>含 bias_update_floor"]

    H --> M["residual_slow = LPF(residual)"]
    K --> N["k_base（静止/运动学习率连续过渡）"]
    L --> O["bias_target 学习更新"]
    M --> O
    N --> O

    P["angle_est / angle_drift_metric<br/>慢漂辅助证据"] --> Q["angle_drift_contrib（小权重）"]
    Q --> N

    K --> R["rate_limit_eff（静止快/运动慢）"]
    O --> S["bias_target"]
    S --> T1["RateLimit -> bias_online"]
    R --> T1

    F --> U["final_gyro = output_lp - bias_online"]
    T1 --> U

    U --> V["内部角度观测<br/>angle_est += final_gyro * dt"]
    V --> P
```

## 3.2 原理说明

### 3.2.1 信号分解原理

输入角速度可理解为：

`raw_gyro = real_motion + bias + noise + temp_drift`

本框架按“先确定性补偿、再统计观测”的顺序处理：

1. 用固定偏置与温漂模型先消除确定性项；
2. 用双支路滤波把“低延迟输出需求”和“稳健检测需求”解耦；
3. 用残差慢分量驱动在线 bias 学习，避免把快速运动误学成偏置。

### 3.2.2 观测器原理

在线 bias 估计本质是一个低带宽自适应观测器。其核心更新为：

`bias_target(k+1) = bias_target(k) + k_eff * confidence_bias_update * residual_slow * dt`

其中：

- `residual_slow` 提供低频证据；
- `k_eff` 决定学习速度；
- `confidence_bias_update` 决定当前可学习程度。

该形式保证学习连续、可控、可限幅。

### 3.2.3 为什么必须做慢分量学习

在动态场景下，`residual` 含有大量真实角速度分量。若直接全量学习，会发生“把运动当偏置”的误学。  
因此先提取 `residual_slow`，只让低频慢变化成分进入学习链，是抑制误学的关键。

### 3.2.4 软门控与最小学习底座原理

- `confidence_static` 反映当前“接近静止”的程度；
- `confidence_bias_update` 反映“允许学习的强度”。

通过：

`confidence_bias_update = bias_update_floor + (1 - bias_update_floor) * confidence_static`

可实现：

- 静止：高权重快速收敛；
- 微动态：中低权重持续修正；
- 明显运动：极低权重慢学习（非零），避免长期冻结。

### 3.2.5 动态限速原理

`bias_target` 是观测目标，`bias_online` 是真正参与补偿的输出。两者分离并通过速率限制连接：

`bias_online <- RateLimit(bias_online, bias_target, rate_limit_eff * dt)`

其中 `rate_limit_eff` 随 `confidence_static` 连续变化：静止放宽、运动收紧。  
这样可以防止即使目标估计波动，最终输出也不会在动态场景快速偏移。

### 3.2.6 角度域慢漂辅助证据原理

角速度残差对超低频慢漂有时不够敏感，因此引入内部角度观测：

1. `angle_est += final_gyro * dt`
2. 快慢分离得到 `angle_drift_metric`
3. 仅将其作为小权重增益修正 `k_eff`

该证据只“辅助增强”学习，不直接生成补偿输出，从而兼顾慢漂敏感性与稳定性。

---

## 4. 设计思路（按模块）

## 4.1 固定偏置与温漂前馈

### 设计目的

- 先消除已知确定性误差，减轻在线观测器负担。
- 将温度相关偏移前馈剥离，减少 bias 观测器误差来源。

### 设计要点

- 固定偏置由离线标定给出，计算开销最低。
- 温漂支持按轴独立参数，利于量产标定。
- 温漂可一键关闭，便于 A/B 验证。

## 4.2 双支路滤波

### 设计目的

- 输出链强调低延迟，避免影响控制/视觉稳定响应。
- 检测链强调稳健性，专门服务静稳判定和学习证据提取。

### 设计要点

- 输出链与检测链解耦，避免“检测需求”拖慢输出相位。
- 检测链同时保留低频（`detect_lp`）和高频运动证据（`hp_motion`/`motion_energy`）。

## 4.3 软门控（连续置信度）

### 设计目的

- 避免“静止学习/运动冻结”的硬切换导致补偿中断。
- 在运动中保留小幅学习能力，降低长时漂移积累。

### 设计要点

- `confidence_static` 表示“当前有多接近静止”。
- `confidence_bias_update` 表示“当前 bias 应该学习多强”。
- 通过 `bias_update_floor` 保证运动时学习权重不为 0。

## 4.4 一次积分 `first_integral`

### 设计目的

- 形成短时趋势证据，提升静稳判定鲁棒性。
- 与瞬时量（`detect_lp`）互补，避免单一指标误判。

### 设计要点

- 采用泄漏积分与限幅，防止长期积累失控。
- 主要用于置信度评估，不直接生成补偿输出。

## 4.5 在线 bias 观测器

### 设计目的

- 连续估计慢变零偏，稳定降低角速度基线误差。

### 核心策略

1. **慢分量学习**：
   - 使用 `residual_slow` 而非全量 `residual`，抑制把快速真实运动误学为 bias。
2. **双学习率过渡**：
   - `k_bias_static`（静止快）与 `k_bias_motion`（运动慢）按 `confidence_static` 连续插值。
3. **目标与输出解耦**：
   - 先更新 `bias_target`，再经动态限速输出 `bias_online`，提升稳定性。

## 4.6 动态限速输出

### 设计目的

- 对在线学习再加一道安全约束，尤其在明显运动时防止 bias 快速偏移。

### 设计要点

- `bias_rate_limit_static`：静止时允许较快跟随。
- `bias_rate_limit_motion`：运动时强限速，降低误学写入速度。
- 两者按 `confidence_static` 连续过渡，避免突变。

## 4.7 角度域慢漂辅助证据

### 设计目的

- 提升系统对“超低频角度慢漂趋势”的敏感度。
- 作为在线学习的辅助证据，增强静止/微动态下慢漂修正能力。

### 设计要点

- 仅作为辅助，不单独决定补偿，不直接输出补偿量。
- 由 `angle_est` 与 `angle_drift_fast` 的快慢分离得到 `angle_drift_metric`。
- 通过 `angle_drift_gain` 与 `angle_drift_max_effect` 对 `k_eff` 施加小幅上调。
- 在明显运动时通过置信度门控自动减弱作用。

---

## 5. 数学实现方式

## 5.1 前端补偿

```c
gyro_after_fixed = raw_gyro - fixed_zero_bias;
temp_bias = temp_enable ? (temp_b0 + temp_b1 * (temperature - temp_ref)) : 0.0f;
gyro_after_temp = gyro_after_fixed - temp_bias;
```

## 5.2 双支路滤波

```c
output_lp += out_lp_alpha * (gyro_after_temp - output_lp);

detect_lp += det_lp_alpha * (gyro_after_temp - detect_lp);
detect_hp = hp_alpha * (detect_hp + gyro_after_temp - last_detect_input);
last_detect_input = gyro_after_temp;

hp_motion = abs(detect_hp);
motion_energy += motion_energy_alpha * (hp_motion - motion_energy);
motion_metric = max(hp_motion, motion_energy);
```

## 5.3 软门控

```c
c1 = clamp(1 - abs(detect_lp) / stationary_gyro_thresh, 0, 1);
c2 = clamp(1 - abs(first_integral) / stationary_integral_thresh, 0, 1);
c3 = clamp(1 - abs(motion_metric) / stationary_hp_thresh, 0, 1);

confidence_static_raw = c1 * c2 * c3;
confidence_static = confidence_alpha * confidence_static
                  + (1 - confidence_alpha) * confidence_static_raw;

confidence_bias_update = bias_update_floor
                       + (1 - bias_update_floor) * confidence_static;
```

## 5.4 一次积分

```c
first_integral = first_integral * integral1_decay + residual * dt;
first_integral = clamp(first_integral, -integral1_max, integral1_max);
```

## 5.5 在线 bias 观测

```c
residual = detect_lp - bias_online;
residual_slow += residual_slow_alpha * (residual - residual_slow);

k_base = k_bias_motion + (k_bias_static - k_bias_motion) * confidence_static;

angle_drift_contrib = gate(confidence_static)
                    * clamp(abs(angle_drift_metric) * angle_drift_gain,
                            0, angle_drift_max_effect);

k_eff = k_base * (1 + angle_drift_contrib);

learning = k_eff * confidence_bias_update * residual_slow * dt;
bias_target += learning;
bias_target = clamp(bias_target, -bias_target_max, bias_target_max);
```

## 5.6 动态限速输出

```c
rate_limit_eff = bias_rate_limit_motion
               + (bias_rate_limit_static - bias_rate_limit_motion) * confidence_static;

bias_online = RateLimit(bias_online, bias_target, rate_limit_eff * dt);

final_gyro = output_lp - bias_online;
```

## 5.7 角度域辅助观测更新

```c
angle_est += final_gyro * dt;
angle_est = clamp(angle_est, -angle_est_limit, angle_est_limit);

angle_drift_fast += angle_drift_alpha * (angle_est - angle_drift_fast);
angle_drift_metric = angle_est - angle_drift_fast;
```

---

## 6. 代码实现映射

## 6.1 配置与状态结构

在 `IMU/Inc/doubleIntegral.h` 中：

- 参数结构：`ZeroDriftConfig_t`
- 状态结构：`ZeroDriftComp_t`
- 调试结构：`ZeroDriftDebug_t`

参数按以下功能分组：

1. 固定偏置/温漂前馈
2. 输出链滤波
3. 检测链滤波
4. 软门控
5. 一次积分
6. 在线 bias 观测器
7. 角度域慢漂辅助观测

## 6.2 核心内部函数

在 `IMU/Src/doubleIntegral.c` 中：

- `ZeroDriftComp_TempBias()`：温漂前馈计算。
- `ZeroDriftComp_ComputeStaticConfidence()`：静稳置信度计算。
- `ZeroDriftComp_ComputeBiasUpdateConfidence()`：bias 更新置信度计算。
- `ZeroDriftComp_UpdateBiasObserver()`：在线 bias 观测与更新。
- `ZeroDriftComp_RateLimit()`：限速器。
- `ZeroDriftComp_UpdateAngleDriftObserver()`：角度域慢漂辅助证据更新。
- `ZeroDriftComp_UpdateEx()`：完整周期主更新函数。

## 6.3 对外接口

- `ZeroDriftComp_SetDefaultConfig()`：默认参数初始化。
- `ZeroDriftComp_Init()`：实例初始化。
- `ZeroDriftComp_UpdateEx(comp, raw_gyro, temperature, dt)`：推荐主接口。
- `ZeroDriftComp_GetDebug()`：输出调试观测量。
- `ZeroDriftComp_Reset()`：状态复位。

兼容接口 `ZeroDriftComp_Update()` 仍保留，但新工程建议使用 `UpdateEx`。

---

## 7. 主循环集成方式（main.c）

当前集成方式：

1. 启动阶段调用 `ZeroDriftComp_InitSystem()`。
2. 按轴配置 `ZeroDriftConfig_t` 参数并 `Init`。
3. 每个采样周期读取温度并调用：

```c
GyroAData.gyro_x = ZeroDriftComp_UpdateEx(&zero_drift_comp[0], GyroAData.gyro_x, imu_temp_c, (float)dt);
GyroAData.gyro_y = ZeroDriftComp_UpdateEx(&zero_drift_comp[1], GyroAData.gyro_y, imu_temp_c, (float)dt);
```

4. 用补偿后角速度执行后级积分：`IMU_Calculate_Angle_From_Gyro()`。
5. 按需调用 `ZeroDriftComp_GetDebug()` 上报观测量。

---

## 8. 调试量定义与使用

推荐上位机重点观测：

- 输出相关：`final_gyro`, `output_branch`, `detect_gyro`, `temp_bias`
- bias 相关：`bias_target`, `bias_online`
- 置信度相关：`confidence_static_raw`, `confidence_static`, `confidence_bias_update`
- 学习证据：`residual`, `residual_slow`, `first_integral`
- 运动指标：`hp_motion`, `motion_energy`, `motion_state`
- 角度域辅助证据：`angle_est`, `angle_drift_metric`, `angle_drift_contrib`
- 动态生效参数：`k_eff`, `rate_limit_eff`

诊断建议：

- `confidence_static` 长期过低：静稳阈值过严或检测链过敏。
- `bias_online` 在运动时波动大：`k_bias_motion` 或 `bias_rate_limit_motion` 偏高。
- 静止收敛慢：`k_bias_static` 或 `bias_rate_limit_static` 偏低。
- 动态慢漂明显：可小幅增加 `residual_slow_alpha`，并谨慎增加 `angle_drift_gain`。

---

## 9. 参数调优方法（建议顺序）

1. 前端确定性误差
   - 先校准 `fixed_zero_bias`，再标定温漂参数 `temp_b0/temp_b1`。
2. 滤波链
   - 先调 `out_lp_alpha` 保证响应；再调检测链三参数保证稳定判别。
3. 软门控
   - 调三个静稳阈值，使 `confidence_static` 与实际状态一致。
   - 调 `confidence_alpha` 控制置信度抖动。
4. 学习强度
   - 先定 `k_bias_static`，后定 `k_bias_motion`（通常小 1 个数量级）。
   - 调 `bias_update_floor` 控制“运动最低学习量”。
5. 输出安全性
   - 优先压低 `bias_rate_limit_motion`，防止动态误学快速写入。
   - 再增大 `bias_rate_limit_static` 提升静止收敛速度。
6. 角度域辅助证据
   - 先小值启用 `angle_drift_gain`。
   - 用 `angle_drift_max_effect` 限制最大影响，避免过度增强。

---

## 10. 实时性与工程约束

- 全部为一阶滤波、积分、限幅、限速运算，开销低，适合 STM32 实时循环。
- 不使用动态内存，状态全部在结构体中。
- 不依赖加速度计，纯陀螺可独立运行。
- 关键状态均可调试输出，便于上位机闭环调参与问题定位。

---

## 11. 建议的验收指标

建议从以下维度验证：

1. 静止 1~3 分钟：
   - `bias_online` 是否平滑收敛；
   - `final_gyro` 零均值是否明显改善。
2. 微动态扫描：
   - `confidence_bias_update` 是否维持小正值；
   - `bias_online` 是否缓慢连续更新。
3. 明显运动：
   - `rate_limit_eff` 是否显著降低；
   - `bias_online` 是否避免快速跟随运动分量。
4. 长时积分角度：
   - 对比补偿前后累计角度误差，确认慢漂抑制效果。

该文档可作为当前实现的设计与联调基线，后续如调整参数或策略，应同步更新文档中的公式与参数说明。
