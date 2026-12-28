# PaperShelf

[![Version](https://badgen.net/github/tag/jonaprieto/papershelf-linux?label=version)](https://github.com/jonaprieto/papershelf-linux/tags)
[![Test](https://github.com/jonaprieto/papershelf-linux/actions/workflows/test.yml/badge.svg)](https://github.com/jonaprieto/papershelf-linux/actions/workflows/test.yml)
[![Omarchy app](https://badgen.net/badge/Omarchy/app/orange)](https://omarchy.org)
[![Built with Qt](https://badgen.net/badge/built%20with/Qt%20and%20C%2B%2B/green)](https://doc.qt.io/qt-6/)
[![License: AGPL-3.0](https://badgen.net/badge/license/AGPL-3.0/blue)](LICENSE)

A PDF reader and research library for [Omarchy](https://omarchy.org). It is the Linux version of [PaperShelf for Mac](https://github.com/jonaprieto/papershelf).

<img src="screenshot.png" alt="A paper with four highlights, and their notes in a list on the right" width="820">

## Install

There is no package yet, so build it from source:

```bash
omarchy pkg add base-devel cmake libmupdf qt6-base qt6-declarative qt6-svg sqlite
git clone https://github.com/jonaprieto/papershelf-linux.git
cd papershelf-linux
bin/build
cmake --install build --prefix ~/.local
```

PaperShelf is then in the app launcher.

## Use

Press `Ctrl+Shift+O` and choose the folders where your papers are. PaperShelf reads them where they are and notices when they change. It does not copy or move them.

- **Search** titles, authors, tags and the text inside the papers with `/`. Every command is in the palette, on `Ctrl+K`.
- **Mark** a passage by selecting it and pressing a number. Each colour has a meaning, and you can change both for the whole library, one folder or one paper.
- **Write notes** on a mark with `N`. Marks and notes are saved inside the PDF, so other readers show them too. PaperShelf also keeps a Markdown copy beside the paper; you can turn that off.
- **Read two papers** side by side with `Ctrl+\`.
- **Cite** with `B`, which copies the BibTeX entry. PaperShelf looks it up by DOI, arXiv number, ISBN or title.
- **Rename** papers by a pattern such as `[date]-[name]`, and undo it with `Ctrl+Z`.
- **Find duplicates** with `Ctrl+D` and move the copies to the trash.

### Shortcuts

Press `?` to see every shortcut. You can change them in the settings.

| Key | What it does |
| --- | --- |
| `Ctrl+K` | Open the command palette |
| `/` | Search the library |
| `Ctrl+0` | Show the library |
| `H` `J` `K` `L` | Move in the page or the list |
| `G` | Go to a page |
| `Ctrl+F` | Find in this paper |
| `1` to `9` | Mark with a highlighter |
| `N` | Write a note |
| `A` | Ask AI about the selection |
| `Ctrl+Z`, `Ctrl+Shift+Z` | Undo and redo |
| `T` | Tag this paper |
| `B` | Copy its citation |
| `F2` | Rename its file |
| `Ctrl+,` | Open the settings |
| `Q` | Quit |

## AI

Questions go to the agent and the account you already use in Omarchy. PaperShelf keeps no keys, and nothing is sent until you press Send.

Agents can also use the library themselves: search and read papers, add highlights and notes, tag, cite and find duplicates. Connect one with its command:

```bash
claude mcp add --scope user papershelf -- ~/.local/bin/papershelf mcp
codex mcp add papershelf -- ~/.local/bin/papershelf mcp
```

Agents can't rename files unless you allow it in the settings. Even then, an agent must show you the new names first.

## Update

```bash
git pull
bin/build
cmake --install build --prefix ~/.local
```

## Development

| Command | What it does |
| --- | --- |
| `bin/build` | Builds into `build/` |
| `bin/test` | Builds and runs every test without a display |
| `bin/lint` | Checks the format, the QML and the C++. `bin/lint --fix` formats first |

`bin/lint` also needs `clang` and `desktop-file-utils`. GitHub runs the lint and the tests on every push.

The C++ in `src/` holds the logic, and the QML files hold only the interface. The interface's sizes and colours are in `src/Look.qml`.

## Languages

English and Spanish. To add another, copy `src/i18n/es.json` to a file named after its language code, translate the values and list the file in `src/resources.qrc`.

## License

[AGPL-3.0](LICENSE), like the [MuPDF](https://mupdf.com) library that draws the pages.
