# Roadmap

## Completed

- [x] **Online Zero-Drift Compensation** — Dual-branch filtering with adaptive bias observer
- [x] **Short-Term Relative Angle** — Leaky integration for drift-free change-angle output
- [x] **Startup Self-Calibration** — Automatic bias estimation during power-on static phase
- [x] **Bias Memory** — Runtime bias persistence with stability detection and confidence gating
- [x] **Parameter Profile System** — Physical-parameter-driven configuration (tau, noise std → coefficients)
- [x] **Temperature Feedforward Framework** — Compensation structure ready for calibration data
- [x] **AI-Generated Documentation** — Complete technical docs and wiki generated with Claude Code and Qoder

## Near-Term

- [ ] **Temperature Drift Calibration** — Collect real temperature sweep data, inject b0/b1 coefficients
- [ ] **Non-Volatile Bias Storage** — Port BiasMemory_Save() to Flash/EEPROM/Backup SRAM
- [ ] **Complementary Filter** — Fuse gyro angles with accelerometer for long-term stability
- [ ] **Unit Test Framework** — Integrate Unity/CMock for algorithm module testing
- [ ] **SPI Interface Support** — Add SPI transport option for MPU6050

## Mid-Term

- [ ] **Kalman Filter Integration** — State estimation with gyro + accel fusion
- [ ] **Multi-Sensor Support** — Abstract IMU interface for ICM-42688, BMI270, etc.
- [ ] **CI/CD Pipeline** — Automated build, lint, and test with GitHub Actions
- [ ] **Performance Profiling** — Measure CPU load, memory footprint, interrupt latency
- [ ] **RTOS Integration** — FreeRTOS task-based architecture with proper synchronization

## Long-Term

- [ ] **Closed-Loop Control** — Use relative angle output for motor/actuator control
- [ ] **Motor Driver Module** — PWM + encoder integration for servo control
- [ ] **Communication Protocol** — CAN / UART protocol for multi-board systems
- [ ] **OTA Update** — Flash-based firmware update mechanism
- [ ] **Documentation Site** — GitHub Pages with interactive algorithm visualization
