# `<file>.PRG.WRAP` (`#VERANDA-WRAP 1`)

A plain X16 `.PRG` can carry a sidecar in the same folder, named `<full-prg-filename>.WRAP` (for example `SNAKE.PRG.WRAP`). The desktop matches that name case-insensitively. A PRG name longer than 45 characters is left alone: `<name>.WRAP` would pass the shell's 50-character `NAMELEN`.

The file is 7-bit ASCII with LF line endings (CR is ignored, no BOM). At most 64 characters are kept from each line, and at most 2048 bytes are read. Blank lines and `#` comment lines are ignored, except that the first non-blank line must be exactly `#VERANDA-WRAP 1`. A missing header, or a version greater than 1, makes the desktop ignore the sidecar and use the default PRG behaviour.

## Keys

`key=value`, lowercase, no spaces around `=`. The first occurrence wins. Unknown keys are ignored.

| Key | Value |
|---|---|
| `name=` | Display name, 1–24 printable ASCII characters. Longer values are truncated. Empty falls back to the file name. The Run dialog uses this name. |
| `mode=` | `fullscreen` (default) or `windowed`. Any other value is treated as `fullscreen`. Version 1 still launches full-screen through BASIC; the Run dialog notes when `windowed` was requested. |
| `args=` | Optional, 0–32 printable ASCII characters. Parsed and stored; not yet passed to BASIC `LOAD`/`RUN`. |

## Icons

The palette alphabet is the same as `icon.txt` / `small.txt`: `.` transparent, `K` theme ink, `a`–`o` icon palette row 12 entries 1–15.

- `[icon]` is optional and is followed by exactly 32 lines of 32 characters.
- `[small]` is optional and is followed by exactly 16 lines of 16 characters. If `[icon]` is present and `[small]` is omitted, the desktop derives a 16×16 icon from the 32×32 one.
- A block ends at the next `[...]` header, a `key=value` line, or the end of the file.
- Invalid dimensions or a character outside the alphabet fall back to the generic `*Prg` icon for that block only. Valid keys still apply.

The directory view and dock pins draw a valid sidecar icon, and fall back to `*Prg` when none is present. Lookup happens when the icon is drawn, not during the folder listing.

## Example

```
#VERANDA-WRAP 1
name=Snake
mode=fullscreen
[icon]
................................
...
```

Project-X16 writes this format from the Veranda project page and from `--wrapper get|set`.
