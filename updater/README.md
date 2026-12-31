# VRX-Updater
Windows app (.NET Framework 4.8, already part of Windows 10 and 11). Build: `dotnet build -c Release -o out`, on Windows or Linux.

- `FirmwareImage.cs` reads the hex and refuses anything outside 0x08005000 to 0x08017FFF, damaged files, and files that aren't a program for this receiver.
- `Flasher.cs` is the update protocol. `HidLink.cs` is the USB side. `MainForm.cs` is the window.

## tests
A simulated receiver: Artery's published F415 USB bootloader source (utilities/at32f415_usb_iap_demo in github.com/ArteryTek/AT32F415_Firmware_Library, not copied here) compiled for a PC with flash and USB replaced (`sim.c`, `stubs.h`). `fake.c` stands in for the Windows USB calls under Mono on Linux. `T.cs` runs our code, or SpeedyBee's own updater code, against it; `cmp.py` compares the USB traffic and the resulting flash. `P.cs` tests the hex reader, `G.cs` clicks through the window. These were run by hand from ~/sim with paths to match, so they need adjusting to run elsewhere.
