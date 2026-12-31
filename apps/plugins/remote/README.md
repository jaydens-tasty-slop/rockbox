# Remote control

The player as a keyboard, media remote and mouse for a computer over USB.

- `remote_control.c` waits for the cable; `pages.c` has the buttons of each
  page as tables; `touchpad.c` is the mouse.
- What is sent goes through `reports.c`, which keeps it until it has been
  taken: a lost release would leave a key pressed on the computer.
- `sender.h` is what carries it. For USB that is `rb->usb_remote`
  (firmware/export/usb_remote.h), a USB driver of its own that is on only
  while this is open. The Clicker (`../bluetooth/clicker`)
  has the same pages and `rb->bt_remote`.
- The simulator has no USB: `fake_usb_remote.c` logs what a computer would get.
- `make -C tests` tests the queue and the USB driver natively.
