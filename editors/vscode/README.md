# Monorax for VS Code / VSCodium

Editor support for `.rax` files:

- **File icon**: the Monorax logo next to every `.rax` file.
- **Syntax highlighting**: keywords, types, numbers, operators, `##`
  comments, function names after `cell`, and shape names (after `shape`,
  and `Point p` or `Point(x: 1)`). A `;` is shown as an error.
- **Orbit and Args stand out**: `Orbit` (a file's global variables) and
  `Args` (the program's command-line options) are shown in bold and in
  colors of their own (orange and teal by default), whatever the color
  theme.
- **Editing help**: `Ctrl+/` toggles a `##` comment, and brackets are closed
  and indented for you.
- **Live error checking**: the Monorax parser runs as you type, and its error
  is underlined in the editor and listed in the Problems panel
  (`Ctrl+Shift+M`). A file without errors shows the parser's warnings
  instead (such as a scroll that is opened but never used).

## Installing (local, from this repo)

1. Build the parser, which does the checking:

   ```sh
   mkdir -p build
   gcc -Wall -Wextra -o build/parser src/compiler/*.c
   ```

   (Running `bin/monorax` on any program builds it too.)

2. Link this folder into the editor's extensions folder:

   ```sh
   # VSCodium (Flatpak)
   ln -s "$PWD/editors/vscode" ~/.var/app/com.vscodium.codium/data/codium/extensions/monorax.monorax-0.2.0
   # VS Code
   ln -s "$PWD/editors/vscode" ~/.vscode/extensions/monorax.monorax-0.2.0
   ```

3. Reload the window: `Ctrl+Shift+P` → **Developer: Reload Window**.

Because it is a link, changes to these files only need a window reload.
**Rebuild the parser after changing a file in `src/compiler/`**, otherwise the
editor keeps checking with the old one.

If the editor doesn't pick the extension up, use `Ctrl+Shift+P` →
**Developer: Install Extension from Location...** and choose this folder.

## How the checking works

[`extension.js`](extension.js) writes the editor's current text to a
temporary file, runs `parser` on it, and reads the error from stderr:

```
[ERROR 1 - Expected }, Got end of file on ln 3]
```

The parser gives a line but no column, so the extension underlines the first
match of the `Got` token on that line (or the end of the line for `newline`
and `end of file`). The parser stops at its first error, so a file shows at
most one error at a time. A file that compiles may get warnings, one per
line:

```
[WARNING - scroll log is opened but never used: ... on ln 4]
```

Each becomes a warning on its whole line (a warning in a fetched file goes
on its `fetch` line, like an error).

## Settings

| Setting | Default | What it does |
|---|---|---|
| `monorax.parserPath` | `${workspaceFolder}/build/parser` | Which parser program to run (user settings only: a folder's own settings can't change it) |
| `monorax.checkWhileTyping` | `true` | Turn off to check only on open and save |
| `monorax.highlightOrbit` | `true` | Show `Orbit` and `Args` in bold and in their own colors |

Their colors are the theme colors `monorax.orbitForeground` and
`monorax.argsForeground`. To pick others, add them to your settings:

```json
"workbench.colorCustomizations": {
    "monorax.orbitForeground": "#40C4FF",
    "monorax.argsForeground": "#FF80AB"
}
```

## Files

| File | What it is |
|---|---|
| `package.json` | Tells the editor about the language, file extension, icon and settings |
| `extension.js` | Runs the parser and shows its errors and warnings; colors `Orbit` and `Args` |
| `syntaxes/monorax.tmLanguage.json` | Highlighting rules. Keep the keywords in step with `KEYWORDS[]` in `src/compiler/lexer.c` |
| `language-configuration.json` | Comment style, brackets, indentation |
| `icons/monorax.svg` | File icon: the flat logo, cropped and with thicker lines so it shows at 16 px |
