# Proxmark5 for Flipper Zero

Run a Proxmark5 from the Flipper Zero. The Flipper talks to the PM5 over the
PM5's extended USB-C port (CEP), so no computer or phone is needed.

## Requirements

- A Proxmark5 on current Proxmark3 firmware with CEP support.
- The PM5 FPGA image loaded, for any LF or HF function.
- A PM5 with the BWM add-on for battery, Wi-Fi, BLE and BWM Power Settings.

Plug the PM5 into the Flipper and open Proxmark5 from Apps → RFID. A splash
shows for two seconds while it connects, then the main page shows the
connection result and Read, Saved, Capture and Hardware.

## Read

- **HF 14a Reader** and **Hitag2 Reader** show the selected tag's UID.
- **EM4100 Reader** reads an EM4100 ID and can save it as a Flipper RFID key.
- **T5577 Info** reads and decodes the T5577 configuration block.
- Reads can be saved and reopened from Saved → Tag Reads.

## Saved

- **EM4100 Tags** lists EM4100 keys saved in the Flipper's lfrfid folder.
- **Tag Reads** reopens saved HF 14a, Hitag2 and T5577 reads.
- **LF Waveform** and **HF Waveform** reopen saved captures.

## Capture

- **LF Waveform** and **HF Waveform** capture a waveform from the PM5 antenna.
  Pan and zoom the plot and save it.
- Captures use the Proxmark .pm3 format, so they also open in the Proxmark3
  client. LF captures use 16,384 samples, or 8,192 when the Flipper is low on
  RAM (shown as LF: low RAM).

## Hardware

- **Hardware Status** shows PM5 link diagnostics, BWM battery details,
  Wi-Fi state and IPv4 address, and BLE state, name, pairing and bonded
  device count. Press OK to refresh.
- **Antenna Check** measures LF and HF antenna voltage, with a live view.
- **PM5 Report** shows the PM5 status report. Scroll with Up and Down.
- **BWM Power Settings** changes BWM power save and Wi-Fi sleep. Press OK to
  edit, Left/Right to choose and OK to apply. Back before Apply discards the
  edit.

## Hardware → Standalone Modes

Requires PM5 firmware built with `STANDALONE=PM5MULTI`. Older launcher builds offer four fixed slots.

**Hold Left** on any slot to open Setup. From slot 1, **Up → OK** also works.
Choose a layout with Up and Down. Press OK to apply or Back to cancel.
The PM5 uses the new layout on the next button hold. Hidden favourites stay saved.
The cursor stays on the same slot unless the new layout hides it, in which case it returns to slot 1.

- **1 · Single** runs slot 1 directly when you release the PM5 button.
- **4 · Classic** uses one LED per favourite, from D through A.
- **15 · Extended** uses binary LEDs. A, B, C and D represent 8, 4, 2 and 1.

### Editing favourites

Up and Down select a row. In Extended, the list scrolls through all 15 slots.

- **Tap Left (Assign)** to edit the highlighted slot. The picker opens on its current assignment. Press OK to save a change or Back to return without saving.
- To clear a favourite, select **(empty)** on the first page and confirm the slot number with OK.
- **Right (Modes)** opens the installed modes. Left and Right change pages. Back returns to the slots.
- **OK** runs the selected mode or opens the picker for an empty slot.

The app reads the slots back after a change. While a message such as **Saved** replaces the button labels, OK only dismisses the message.
Reopen the page to see edits made in the client. **Changed on PM5** means the settings changed while you were editing. Press Retry to reload.

### Stopping a mode

Press **OK (Stop mode)** while a mode is running. Pressing **Back** instead leaves the screen without sending a stop request. The app ignores Back while a stop or save is in progress.
If you reopen Standalone Modes and the PM5 does not reply, press **Left (Stop)**.

The app asks the PM5 to exit and checks for a fresh ping reply. **PM5 responding** means the device is answering commands again. Press **Reload** to read the slots. If you see **Stop unconfirmed**, try the PM5 button. A mode that has stopped checking for commands cannot be stopped remotely.

## Links

- [Proxmark3 firmware](https://github.com/RfidResearchGroup/proxmark3)
- [PM5 and Flipper usage](https://github.com/RfidResearchGroup/proxmark3/blob/master/doc/md/PM5_Start_Here/PM5-FLIPPER-USAGE.md)
- [Screenshots](https://github.com/RfidResearchGroup/Proxmark5_FlipperZero_FAP/tree/master/screenshots)

## Credits

- **DXL**: original app, CEP handshake and PM5 CEP firmware
- **Tom Harkness**: CEP transport fixes, HF 14a Reader, Hardware Status,
  release and catalog
- **Adrian Stepien**: readers, saved reads, waveform capture, Antenna Check,
  PM5 Report, BWM Power Settings, DMA CEP transfers
- **Msprg**: frame cache and Hitag2 page fixes
- **Iceman** and **Philippe Teuwen**: Proxmark3 firmware, review and
  maintenance

## License

GPL-3.0-or-later. See LICENSE.
