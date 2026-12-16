# Fake BSOD for DOS

This is a DOS text-mode adaptation of the Windows 9x exception-screen display.
It draws the same blue-screen layout, title bar, exception text, and blinking prompt
directly into VGA text memory. Press any key to return to DOS. It only changes the screen;
it does not crash the machine.

The Windows version's Ctrl+Alt+Del behavior is intentionally omitted: in DOS that key chord
is handled by the PC/VM and can reboot it. Lines marked `/W:` or `/D:` let the text say what Ctrl+Alt+Del will actually do: Windows is
detected with INT 2Fh AX=1600h.

When the program was started from an 80x25 text screen, that screen is saved and put back
afterwards, so the crash screen disappears without clearing the prompt. The blink timer reads
the BIOS tick counter directly, so a crash screen left up past midnight neither stops blinking
nor makes DOS miss the date change.

## Text

No text is built into the program. Give it on the command line:

```
FAKEBSOD /T:Windows "A fatal exception has occurred." /P:"Press any key to continue"
```

| Argument | Meaning |
|---|---|
| `/T:text` | title block |
| `/P:text` | prompt, followed by a blinking cursor |
| `/L:text`, or any other argument | a line of text |
| `/W:text` | a line shown only under Windows |
| `/D:text` | a line shown only in plain DOS |
| `@file` | read one item per line from a file, without quotes |

Double quotes group words. DOS limits a command line to about 126 characters, so use a file for
anything longer; `FAKEBSOD.TXT` is an example (`FAKEBSOD @FAKEBSOD.TXT`). Up to 20 lines are shown,
and each is cut off at the edge of the 80-column screen. With no text, a usage message is printed.

## Run

Copy `FAKEBSOD.EXE` to a DOS drive and run it with your text (see above). Any key dismisses the display and
returns to the previous video mode and cursor position.

On Windows 95, keep `FAKEBSOD.PIF` and `FAKEBSOD.TXT` next to `FAKEBSOD.EXE` and launch the PIF,
which passes `@FAKEBSOD.TXT`. Its full-screen
setting applies to the Windows 95 enhanced-mode DOS session; it does not force Windows itself
to switch to DOS mode.

This software is Licensed under MIT, see `LICENSE` for the license.
