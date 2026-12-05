# CarController V3

An open-source controller for Kewet and Buddy electric cars. This project modernizes the core functions of the original CarController into a new system with CAN bus-based expansion modules for adding functionality to your vehicle.

The software exposes as many functionalities as possible via CAN bus, allowing other devices to control the car and make decisions based on information provided by the CarController.

## Architecture

Simplified overview of the CarController V3 architecture:

![CarController V3 Architecture](Documentation/diagrams/simplified_overview.png)

The system implements core CarController functions including display, relay support, and various analog inputs and outputs. It includes low voltage side measurements, with high-voltage measurements handled by optional modules that can be installed as needed.

## Specifications
### Low Voltage Side
- **Input Range:** 8V to 14V
- **Current Rating:** 500 mA
- **Onboard Supplies:**
  - 5V @ todo current rating
  - 3.3V @ TODO current rating
  - -12V @ 20 mA

### High Voltage Side
- **Input Range:** 48V to 150V (supports motor replacement kits up to 144V)
- **Current Rating:** 0.1A (measurements only)

### Mechanical Compatibility
- Compatible with aluminum enclosure (V1 CarController)
- Compatible with black plastic enclosure (V2 CarController)

## BMS (Battery Management System)

A key feature of the V3 is the ability to connect an external BMS via RS485 or UART. If no BMS is connected, an optional ADC board module can be installed to measure voltage and current, with all data exposed via CAN bus.

## PCBs

### CarControllerV3 (Main)
The primary PCB for the CarController.

### BMS_CAN_MOD
A module for connecting a BMS to the CarController over CAN bus. Supports:
- UART (3.3V / 5V)
- RS485
- CAN bus (direct connection)

### BMS_EXTERNAL
Experimental module for integrating legacy BMS functionality. Currently in development.

## Tools & Plugins

### KiCad Plugins
- **Fabrication Tool** – Generates production packages
- **Via Stitching** – PCB via stitching

### AI-Assisted Review
- **Kicad-happy** – Project design review and analysis