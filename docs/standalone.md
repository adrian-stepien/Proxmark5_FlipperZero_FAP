# Standalone modes on Flipper Zero

Open **Proxmark5 → Hardware → Standalone Modes**. The PM5 stores the favourites. Reopen the page after editing them in the client with `pm5 modes favs`.

| Up / Down select a slot | Right opens Modes |
| :---: | :---: |
| ![Slot 3 selected in a four-slot layout](images/standalone-slots.png) | ![Installed modes on page one](images/standalone-modes.png) |

**OK** runs a filled slot or edits an empty one. In **Modes**, use **Left / Right** to page, **OK** to run without saving a favourite and **Back** to return to the slots.

## Edit a favourite

| Tap Left to edit | Confirm before clearing |
| :---: | :---: |
| ![Assign slot 3 with the current mode highlighted and (empty) at the top](images/standalone-assign.png) | ![Clear slot 3 confirmation](images/standalone-clear.png) |

- **Up / Down** move one row. **Left / Right** change pages. **OK** saves. **Back** cancels.
- To clear a slot, choose **(empty)** on page 1. Press **OK**, check the slot number and press **OK** again.
- While **Saved** or **Slot cleared** is visible, **OK** only dismisses the message.

## Change the layout

**Hold Left** on any slot. From slot 1, **Up → OK** also opens Setup.

| Up from slot 1 | Up / Down choose a layout |
| :---: | :---: |
| ![Slots heading selected with Change below](images/standalone-heading.png) | ![15 binary LED slots highlighted before applying](images/standalone-layout.png) |

**OK** applies the layout. **Back** cancels. Hidden favourites stay saved. Older PM5MULTI builds have four fixed slots and no Setup menu.

## PM5 button and LEDs

Hold the PM5 button for **one second**, then release.

| Layout | Slot LEDs |
| --- | --- |
| **1 · Single** | Slot 1 starts directly. The mode controls its LEDs and exits to idle. |
| **4 · Classic** (default) | One LED per slot. **1 = D**, **2 = C**, **3 = B**, **4 = A**. |
| **15 · Extended** | Add the lit LEDs. **A = 8**, **B = 4**, **C = 2**, **D = 1**. **B + D** means slot **5**. |

- The antenna RGB LED turns **blue** in the button menu. Tap to cycle. Hold for one second to select or leave on **Back** (A–D off).
- **Red** means a mode is running from the menu, client or Flipper. An empty slot flashes **A**.
- With BWM, idle is **dim green** on battery and **off** on USB. Double-click at idle to power off.

## Stop a mode

Press **OK (Stop mode)**. **Back** only ends the wait. If you already left, reopen the page and press **Left (Stop)** when offered.

## Messages

| Message | What to do |
| --- | --- |
| **PM5 responding** | Press **OK (Reload)** to see the slots. |
| **Stop unconfirmed** | Use the PM5 button. Some modes ignore remote requests. |
| **Changed on PM5** | Press **Retry** to reload before editing. |
| **No PM5MULTI** | The firmware lacks the launcher. It requires `STANDALONE=PM5MULTI`. |
| **Check PM5 build** | The PM5 answered a ping but the launcher did not reply. Check the firmware build. |
