# Contributing

Thank you for your interest in this project! Here's how you can contribute.

## Getting Started

1. Fork this repository
2. Create a feature branch: `git checkout -b feature/your-feature`
3. Make your changes
4. Test on real hardware (NUCLEO-H563ZI + MPU6050)
5. Submit a pull request

## Development Environment

- **IDE**: STM32CubeIDE (recommended) or Keil MDK
- **Toolchain**: GNU ARM Embedded (`arm-none-eabi-gcc`)
- **Hardware**: NUCLEO-H563ZI + MPU6050 breakout via I2C

## Code Style

- Follow existing code conventions in `Core/Src/main.c` and `IMU/Src/`
- Use Doxygen-style comments for public functions
- Keep functions focused and well-documented
- Use `USER CODE BEGIN/END` markers for CubeMX-generated files

## Testing

Currently, testing is hardware-based:

1. Build the firmware
2. Flash to NUCLEO-H563ZI
3. Connect serial terminal (115200, 8N1)
4. Observe gyro angle output in static and dynamic conditions
5. Verify zero-drift compensation behavior over time

## Pull Request Guidelines

- Describe what your change does and why
- Include test results (serial output, screenshots, etc.)
- Keep PRs focused on a single feature or fix
- Update documentation if adding new modules or changing APIs

## Reporting Issues

When reporting issues, please include:

- Hardware setup (board, sensor, wiring)
- Build configuration (STM32CubeIDE / Keil / Make)
- Steps to reproduce
- Expected vs. actual behavior
- Serial output if applicable
