# NXP Application Code Hub
[<img src="https://mcuxpresso.nxp.com/static/icon/nxp-logo-color.svg" width="100"/>](https://www.nxp.com)

## Hand Gesture Recognition Based on MIMXRT700


Hand key points detection and gesture recognition  from USB Camera based on MIMXRT700-EVK .
6 types of gesture is supported:OpenPalm, Fist, ThumbUp, Victory, ILoveYou, PointingUp.

The VGPU inside of RT700 is used for image process and display.

NPU can be utilized for hand gesture detection and inference.

There are four models within the demo: palm detector, hand landmark, hand embedding, and hand gesture classifier.

The application diagram is shown as:

![](image/application_diag.jpg)

The software work flow is shown as figure:

![](image/hand_gesture_flow.jpg)


#### Boards: MIMXRT700-EVK
#### Categories: AI/ML
#### Peripherals: DISPLAY, USB
#### Toolchains: MCUXpresso IDE, VS Code

## Table of Contents
1. [Software](#step1)
2. [Hardware](#step2)
3. [Setup](#step3)
4. [Results](#step4)
5. [FAQs](#step5) 
6. [Support](#step6)
7. [Release Notes](#step7)

## 1. Software<a name="step1"></a>

- Download SDK_2509_MIMXRT700 from NXP official website
- Download and install MCUXpresso IDE or VS Code with MCUXpresso extension
  

## 2. Hardware<a name="step2"></a>

- [MIMXRT700-EVK board](https://www.nxp.com/design/design-center/software/development-software/mcuxpresso-software-and-tools-/i-mx-rt700-evaluation-kit:MIMXRT700-EVK)
- [LCD Panel:RK055HDMIPI4MA0](https://www.nxp.com/design/design-center/development-boards-and-designs/i-mx-evaluation-and-development-boards/5-5-lcd-panel:RK055HDMIPI4M)
- USB Camera: UVC Compatible Camera ([AliTaoBao](https://item.taobao.com/item.htm?id=703612387668&mi_id=0000zZdz6U1I2PsPjGbvZ3EgPe-8jTwwxT5CnVYL05SvC_Q&skuId=4950244132041&spm=tbpc.boughtlist.suborder_itemtitle.1.63642e8dJb5OeO) or [AliEpress](https://www.aliexpress.com/item/1005005249688226.html?gatewayAdapt=esp2glo#nav-specification))
- Micro-USB Cable
- USB Type-A to Micro-USB OTG Cable (for connecting USB camera)
- AC Adapter (5V power supply)

## 3. Setup<a name="step3"></a>

### 3.1 Step 1

- Git clone the repository
- Install the MCUXpresso
- Install SDK in MCUXpresso
- Import project from cloned repository

### 3.2 Step 2

- Connect the LCD Panel (RK055HDMIPI4MA0) to the designated display interface on the MIMXRT700-EVK board (J52)
- Connect the USB Camera to the board's USB OTG0 (J40) using the USB Type-A to Micro-USB OTG Cable
- Select 1&2 connected in J2 to enable AC power to the LCD Panel
- Connect AC adapter to power the MIMXRT700-EVK board
- Connect Debug USB through micro-USB cable from the board to your development computer for programming and debugging
- Turn on the board power switch located on the MIMXRT700-EVK board


## 4. Results<a name="step4"></a>

After successful setup and execution of the hand gesture recognition demo on MIMXRT700-EVK, you can expect the following results:

![](image/hand_rec_whole.jpg)

When showing your hand in front of the camera, the recognition resuults will be displayed on the LCD screen:

![](image/hand_rec_run.jpg)


## 5. FAQs<a name="step5"></a>



## 6. Support<a name="step6"></a>



#### Project Metadata

<!----- Boards ----->

<!----- Categories ----->
[![Category badge](https://img.shields.io/badge/Category-AI/ML-yellowgreen)](https://mcuxpresso.nxp.com/appcodehub?category=aiml)

<!----- Peripherals ----->
[![Peripheral badge](https://img.shields.io/badge/Peripheral-DISPLAY-yellow)](https://mcuxpresso.nxp.com/appcodehub?peripheral=display)
[![Peripheral badge](https://img.shields.io/badge/Peripheral-PWM-yellow)](https://mcuxpresso.nxp.com/appcodehub?peripheral=pwm)

<!----- Toolchains ----->
[![Toolchain badge](https://img.shields.io/badge/Toolchain-MCUXPRESSO%20IDE-orange)](https://mcuxpresso.nxp.com/appcodehub?toolchain=mcux)
[![Toolchain badge](https://img.shields.io/badge/Toolchain-VS%20CODE-orange)](https://mcuxpresso.nxp.com/appcodehub?toolchain=vscode)

Questions regarding the content/correctness of this example can be entered as Issues within this GitHub repository.

>**Warning**: For more general technical questions regarding NXP Microcontrollers and the difference in expected functionality, enter your questions on the [NXP Community Forum](https://community.nxp.com/)

[![Follow us on Youtube](https://img.shields.io/badge/Youtube-Follow%20us%20on%20Youtube-red.svg)](https://www.youtube.com/NXP_Semiconductors)
[![Follow us on LinkedIn](https://img.shields.io/badge/LinkedIn-Follow%20us%20on%20LinkedIn-blue.svg)](https://www.linkedin.com/company/nxp-semiconductors)
[![Follow us on Facebook](https://img.shields.io/badge/Facebook-Follow%20us%20on%20Facebook-blue.svg)](https://www.facebook.com/nxpsemi/)
[![Follow us on Twitter](https://img.shields.io/badge/X-Follow%20us%20on%20X-black.svg)](https://x.com/NXP)

## 7. Release Notes<a name="step7"></a>
| Version | Description / Update                           | Date                        |
|:-------:|------------------------------------------------|----------------------------:|
| 1.0     | Initial release on Application Code Hub        | March 23<sup>th</sup> 2026 |

