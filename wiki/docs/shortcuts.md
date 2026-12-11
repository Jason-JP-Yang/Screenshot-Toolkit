# Keys and gestures

[Wiki](README.md)

Every key below is handled only while Screenshot Toolkit is running, and only in the situation listed. The rest of the time Windows keeps its own meaning for it. The defaults are set in [`include/sstk/config/hooks.h`](../../include/sstk/config/hooks.h).

## Anywhere

| Keys | What happens |
|---|---|
| <kbd>PrtSc</kbd> | Takes a screenshot of the monitor the pointer is on |
| <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>S</kbd> | Takes a screenshot and opens it in the editing panel to choose the part to keep |

## While a thumbnail is on screen

| Keys or gesture | What happens |
|---|---|
| <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>←</kbd> / <kbd>→</kbd> | Previous or next region |
| <kbd>Win</kbd> <kbd>Shift</kbd> with the back or forward mouse button | Previous or next region |
| <kbd>Win</kbd> <kbd>Enter</kbd> | Starts a scrolling screenshot when that option is selected |
| Hover | Holds the thumbnail on screen |
| Click | Opens the editing panel |
| Drag | Drops the PNG into another app |
| Drag onto the rubbish bin | Deletes the screenshot |
| Swipe left | Dismisses the thumbnail early |
| Right-click or <kbd>Esc</kbd> during a drag or swipe | Cancels it |

## During a scrolling screenshot

| Keys or gesture | What happens |
|---|---|
| <kbd>Win</kbd> <kbd>Enter</kbd>, <kbd>PrtSc</kbd>, or <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>S</kbd> | Finishes it |
| Click the bar | Finishes it |
| Press the thumbnail | Finishes it and acts on the thumbnail at once |
| Five seconds without scrolling | Finishes it |

## In the editing panel

| Keys or gesture | What happens |
|---|---|
| <kbd>Enter</kbd> | Done |
| <kbd>Esc</kbd> | Closes a popover, cancels a stroke, or clears a selection, and otherwise Done |
| <kbd>Ctrl</kbd> <kbd>Z</kbd> | Undo |
| <kbd>Ctrl</kbd> <kbd>Y</kbd> or <kbd>Ctrl</kbd> <kbd>Shift</kbd> <kbd>Z</kbd> | Redo |
| <kbd>Ctrl</kbd> <kbd>+</kbd> / <kbd>Ctrl</kbd> <kbd>−</kbd>, or the wheel | Zoom |
| <kbd>Ctrl</kbd> <kbd>0</kbd> | Fit the picture to the space |
| <kbd>Space</kbd> and drag, or drag with the middle or right button | Pan |
| <kbd>Delete</kbd> or <kbd>Backspace</kbd> | Remove the lasso's selection |
| <kbd>Shift</kbd> and the wheel | Turn the highlighter's chisel |
| Wheel over the ruler | Turn the ruler, by a tenth of a degree with <kbd>Shift</kbd> |
| Right-drag on the ruler | Turn the ruler about where you pressed |
