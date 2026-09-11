CarController V3
================

This project is the open source CarController V3, 
A controller for Kewet and Buddy electric cars.
Goal is to move the core functions of the old CarController into a new system and 
design expansion modules you can use via CAN bus to add new functionality to your car.

Software will expose as many of the functionalities as possible via CAN bus to allow other devices to control the car and make decisions based on the information provided by the CarController.

Architecture
------------

Simplified overview of the CarController V3 architecture
(![Image from Documentation/diagrams/simplified_overview.drawio.png](Documentation/diagrams/simplified_overview.drawio.png))

It implements the old functions of the CarController like display, relay support and 
various analog inputs and outputs. It also includes the low voltage side measurements.
All high-voltage measurements are done by a module you can install, but are not required unless no BMS is connected to the CarController.

Hardware overview
-----------------

Software overview
-----------------

Specifications
--------------
Low voltage side:
Designed for 8V to 14V
Current rating: 500mA

High voltage side:
Designed for 48V to 150v
current rating: 0.1A, only used for measurements.

Note:
150v decided by adding support for the motor replacement kit (motor can handle 144v)+ headroom
https://www.kit-elec-shop.com/gb/about-the-me2401/5937-synchronous-motor-me2401-pmsm-brushless-20kw-hollow-axis.html

Onboard voltages:
5V, rated for 2A
3.3V, rated for 1A
-12V, rated for 20mA

Mechanical:
Compatible with the Alluminium enclosure / V1 CarController
Compatible with the black CarController / V2 CarController

BMS
---
One of the key features of the V3 CC is to be able to connect an external BMS via RS485 or UART.

If no BMS is connected, you can install a ADC-board module in the CarController to add support for measuring the old voltage and current. They will still be exposed via CAN bus to allow other devices to control the car and make decisions based on the information provided by the CarController.

