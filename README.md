# STM32H563 MPU6050 IMU Signal Processing Framework

A real-time gyroscope signal processing framework for STM32H563 + MPU6050, featuring online zero-drift compensation, dual-branch filtering, static confidence estimation, and short-term relative angle output.

## Highlights

- **Online Zero-Drift Compensation** — Adaptive bias observer with fast output path and slow detection path
- **Dual-Branch Filtering** — Separate output and observation branches for response speed vs. stability
- **Static Confidence Estimation** — Three-state motion state machine (moving / transition / static) with hysteresis
- **Short-Term Relative Angle** — Leaky integration for drift-free change-angle with prediction
- **Startup Self-Calibration** — Optional automatic bias estimation during power-on static phase
- **Bias Memory** — Persistent bias storage with stability detection and confidence gating
- **Temperature Feedforward** — Framework for temperature drift compensation (calibration pending)
- **AI-Assisted Development** — Built with Claude Code; includes AI-generated technical documentation and wiki

## Architecture

```
MPU6050 Raw Data (I2C)
    |
    v
IMU_HAL — Physical Unit Conversion
    |
    v
ZeroDriftProfile — Parameter Mapping (tau, noise std → alpha, thresholds)
    |
    v
ZeroDriftComp — Online Drift Compensation
    ├── Output Branch (fast low-pass → final_gyro)
    └── Detect Branch (LP/HP + motion energy → static confidence → bias observer)
    |
    v
    +---> IMU_Calculate_Angle_From_Gyro()  → GyroAngleX/Y (long-term cumulative)
    |
    +---> RelativeAngle_Update()           → angle_x/y (short-term change)
                                        → angle_pred_x/y (predicted)
```

## Directory Structure

```
STM32H563_MPU6050/
├── Core/                          # STM32CubeMX-generated HAL init & main loop
│   ├── Inc/                       # Peripheral headers
│   ├── Src/                       # main.c, GPIO, I2C, TIM, USART, interrupts
│   └── Startup/                   # Cortex-M33 startup assembly
├── IMU/                           # Custom IMU signal processing modules
│   ├── Inc/                       # Algorithm headers
│   └── Src/                       # Algorithm implementations
├── Drivers/
│   ├── BSP/STM32H5xx_Nucleo/     # NUCLEO-H563ZI board support
│   ├── CMSIS/                     # ARM CMSIS & STM32H5 device headers
│   ├── STM32H5xx_HAL_Driver/     # ST HAL driver
│   └── imu/mpu6050/              # MPU6050 register definitions & I2C wrapper
├── docs/                          # Technical documentation
│   ├── ALGORITHM_FRAMEWORK.md     # Algorithm framework overview
│   ├── ZERO_DRIFT_COMP.md         # Zero-drift compensation design
│   ├── ZERO_DRIFT_MAIN_ALGO.md    # Main algorithm deep-dive
│   ├── ZERO_DRIFT_PARAM_TUNING.md # Parameter tuning guide
│   ├── SYSTEM_OVERVIEW.md         # System-level overview
│   └── wiki/                      # AI-generated project wiki (Chinese)
├── data/                          # Example calibration data
│   └── bias_example.csv           # Synthetic bias data for reference
├── tools/
│   └── wiki-to-pdf.py             # Markdown → PDF converter for docs
├── STM32H563ZITX_FLASH.ld         # Linker script (Flash)
├── STM32H563ZITX_RAM.ld           # Linker script (RAM)
├── STM32H563_MPU6050.ioc          # STM32CubeMX project config
└── .gitignore
```

## Key Modules

| Module | Files | Description |
|--------|-------|-------------|
| **ZeroDriftComp** | `IMU/Src/doubleIntegral.c` | Core online drift compensation with dual-branch filtering and bias observer |
| **ZeroDriftProfile** | `IMU/Src/zeroDriftProfile.c` | Maps physical parameters (tau, noise std) to algorithm coefficients |
| **RelativeAngle** | `IMU/Src/relativeAngle.c` | Leaky-integration-based short-term change angle with prediction |
| **GyroStartupCalib** | `IMU/Src/gyroStartupCalib.c` | Optional startup static calibration for automatic bias estimation |
| **BiasMemory** | `IMU/Src/biasMemory.c` | Bias persistence with stability detection and confidence gating |
| **IMU_HAL** | `IMU/Src/IMU_HAL.c` | IMU abstraction layer: I2C read/write, unit conversion, angle integration |
| **MPU6050 Driver** | `Drivers/imu/mpu6050/src/MPU6050_Fun.c` | MPU6050 register map and initialization sequences |

## Getting Started

### Prerequisites

- **Hardware**: NUCLEO-H563ZI + MPU6050 breakout board (I2C connection)
- **Toolchain**: [STM32CubeIDE](https://www.st.com/en/development-tools/stm32cubeide.html) or `arm-none-eabi-gcc` (GNU ARM Embedded)
- **Optional**: Keil MDK (project file in `MDK-ARM/` if available)

### Build with STM32CubeIDE

1. Open STM32CubeIDE
2. Import → Existing Projects into Workspace → select this directory
3. Build (Debug configuration)
4. Flash via ST-LINK

### Build with GNU Make

```bash
# Requires arm-none-eabi-gcc in PATH
make -C Debug all
make -C Debug clean
```

### Hardware Setup

| Signal | STM32H563 Pin | MPU6050 Pin |
|--------|---------------|-------------|
| I2C2_SCL | PB10 | SCL |
| I2C2_SDA | PB11 | SDA |
| VCC | 3.3V | VCC |
| GND | GND | GND |

### Serial Output

Connect USART2 (115200, 8N1) to view output:

```
CAL disabled: using manual bias -4.5600,0.1370
SYS bias source=manual,manual value=-4.5600,0.1370 mem_valid=0 mem_conf=0.000
SYS ready
-0.0012,0.0034,0.0001,-0.0002
-0.0025,0.0068,0.0003,-0.0001
...
```

Output format: `GyroAngleX,GyroAngleY,angle_x,angle_y`

## Configuration

Key parameters in `Core/Src/main.c`:

```c
#define IMU_SAMPLE_RATE_HZ              100.0f
#define USE_GYRO_STARTUP_CALIB          0       // 0=manual bias, 1=auto calib
#define MANUAL_FIXED_BIAS_X             (-4.56f) // deg/s
#define MANUAL_FIXED_BIAS_Y             (0.137f) // deg/s
#define ZERO_DRIFT_DEFAULT_GYRO_NOISE_STD  0.20f // deg/s
#define RELATIVE_ANGLE_LIMIT_DEG        90.0f
#define RELATIVE_ANGLE_RETURN_TAU_SEC   0.20f
```

## Documentation

- [Algorithm Framework Overview](docs/ALGORITHM_FRAMEWORK.md) — High-level architecture and design rationale
- [Zero-Drift Compensation](docs/ZERO_DRIFT_COMP.md) — Detailed compensation algorithm design
- [Main Algorithm Deep-Dive](docs/ZERO_DRIFT_MAIN_ALGO.md) — Full algorithm walkthrough with formulas
- [Parameter Tuning Guide](docs/ZERO_DRIFT_PARAM_TUNING.md) — How to tune noise, tau, and threshold parameters
- [System Overview](docs/SYSTEM_OVERVIEW.md) — System-level description

## Roadmap

- [x] Online zero-drift compensation with dual-branch filtering
- [x] Short-term relative angle with leaky integration
- [x] Startup self-calibration module
- [x] Bias memory with stability detection
- [x] AI-generated technical documentation and wiki
- [ ] Temperature drift calibration (framework ready, parameters pending)
- [ ] Non-volatile bias storage (Flash/EEPROM/Backup SRAM)
- [ ] Complementary filter or Kalman filter for angle fusion
- [ ] SPI interface support for MPU6050
- [ ] Unit test framework integration
- [ ] CI/CD pipeline with automated build

## AI-Assisted Development

This project was developed with extensive AI assistance:

- **Claude Code** — Code generation, refactoring, algorithm design, documentation
- **Qoder** — Automated wiki generation from codebase analysis
- **Technical Docs** — All documents in `docs/` were AI-generated and human-reviewed

The development workflow demonstrates:
1. Algorithm design iteration with AI reasoning
2. Code generation with proper embedded C conventions
3. Automated technical documentation generation
4. Parameter tuning guidance generation
5. Knowledge base construction from code analysis

## License

This project is licensed under the MIT License — see [LICENSE](LICENSE) for details.

Third-party components in `Drivers/` are subject to their respective licenses:
- ST CMSIS: Apache-2.0 (see `Drivers/CMSIS/LICENSE.txt`)
- ST HAL Driver: BSD-3-Clause (see `Drivers/STM32H5xx_HAL_Driver/LICENSE.md`)
- ST BSP: BSD-3-Clause (see `Drivers/BSP/STM32H5xx_Nucleo/LICENSE.md`)

## Acknowledgments

- [STMicroelectronics](https://www.st.com/) — STM32H5 HAL, CMSIS, and NUCLEO board support
- [InvenSense/TDK](https://www.tdk.com/) — MPU6050 reference documentation
- [ARM](https://developer.arm.com/) — CMSIS framework
