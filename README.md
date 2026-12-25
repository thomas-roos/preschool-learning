# Vorschule: the rescue dogs

Learning missions for children before school who cannot read yet. A German voice explains
every task, and everything works with the mouse alone. Made for
[Kids Linux](https://github.com/thomas-roos/yocto-kids-linux) and old laptops: a small C
program with SDL2, without internet and without a 3D driver.

| | |
|---|---|
| ![The menu: nine dogs with their missions](docs/menu.png) | ![What rhymes with Brot?](docs/rhyme.png) |

## Missions

The kinds of tasks are the usual ones of German worksheets for this age (Vorschulblätter).
All pictures, texts and tasks here are our own or free, nothing is copied from them.

| Mission | The child |
|---|---|
| Zählen | counts up to 10 things and chooses the number |
| Mehr oder weniger | compares two amounts |
| Reihe | continues a pattern: AB, AAB, ABB, ABC |
| Was passt nicht? | finds the one that does not belong to the group |
| Schatten | finds the picture for a shadow |
| Reimwörter | finds the rhyme: Haus, Maus |
| Laute | finds the word that begins with the same sound |
| Silben | claps and counts the syllables |
| Spuren | follows a line with the mouse, a first step to writing |

A mission has five tasks, which get harder. A task that is right at the first try earns a bone.
After a mistake the child tries again, without a bone. The bones are counted in
`~/.local/share/vorschule/points`.

The loudspeaker repeats the task. A mouse pointer that rests on a mission, a number or, where
the name matters, a picture says its name.

## Build and try

    tools/dev.sh                 # build and start in a window, needs only podman
    tools/dev.sh check           # test all missions, without a screen
    tools/dev.sh check-memory    # the same, looks for memory errors, too

With the development files of SDL2, SDL2_image, SDL2_mixer and SDL2_ttf on the PC: `make run`,
`make check`. A change of the content needs no new build.

`vorschule -t FOLDER` saves a picture of each mission. `VORSCHULE_SIZE=1366x768` sets the size
of the window and of the test.

To install, give `prefix` to both steps, as it is built into the program:

    make prefix=/usr FONT=/usr/share/fonts/ttf/LiberationSans-Bold.ttf
    make install prefix=/usr DESTDIR=...

## Change the content

- `data/items.txt`: the things, with their syllables, first sound and rhyme.
  `data/texts.txt`: the other spoken texts.
- `tools/pictures.sh` fetches missing pictures, `tools/art.py` draws the dogs and buttons.
- `tools/speech.py VOICE.onnx` speaks missing texts with [Piper](https://github.com/OHF-Voice/piper1-gpl).
  Delete a file in `data/audio` to have it spoken again.
- **Your own voice**: replace a file in `data/audio` by a recording with the same name.

Single short words sound unclear with this voice, so they are spoken with their article. Listen
to every new text: "Klatsche die Silben" sounded like "dieselben".

## Ideas

- Videos as a reward for bones, or as a tenth tile in the menu.

## License

- Program, dogs, buttons and texts: MIT, see [LICENSE](LICENSE).
- `data/img`: [Noto Emoji](https://github.com/googlefonts/noto-emoji) by Google, made smaller.
  Apache 2.0, see [data/img/LICENSE](data/img/LICENSE).
- `data/audio`: spoken with the Piper voice
  [de_DE-thorsten-medium](https://huggingface.co/rhasspy/piper-voices/tree/main/de/de_DE/thorsten/medium).
  The recordings behind it ([Thorsten-Voice](https://github.com/thorstenMueller/Thorsten-Voice))
  and its base voice are CC0. Do not use `thorsten-high`: its base voice "lessac" is not free.

The dogs are our own characters. This project has no connection to any TV series.
