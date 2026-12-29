# Preschool: the rescue dogs

Learning missions for children before school who cannot read yet. A voice explains every
task in German or English, and everything works with the mouse alone. Made for
[Kids Linux](https://github.com/thomas-roos/yocto-kids-linux) and old laptops: a small C
program with SDL2, without internet and without a 3D driver.

| | |
|---|---|
| ![The menu: sixteen dogs with their missions](docs/menu.png) | ![What rhymes with Brot?](docs/rhyme.png) |
| ![Join the dots](docs/dots.png) | ![Paint by numbers](docs/paint.png) |

## Missions

The kinds of tasks are the usual ones of German worksheets for this age (Vorschulblätter).
All pictures, texts and tasks here are our own or free, nothing is copied from them.

| Mission | The child |
|---|---|
| Zählen / Counting | counts up to 20 things and chooses the number |
| Nach Größe ordnen / Order by size | clicks the pictures from small to big, or from big to small |
| Zahlen verbinden / Join the dots | joins up to 20 dots, then the picture appears |
| Malen nach Zahlen / Paint by numbers | chooses a colour and fills the fields with its number |
| Mehr oder weniger / More or fewer | compares two amounts |
| Reihe / Pattern | continues a pattern: AB, AAB, ABB, ABC |
| Was passt nicht? / Odd one out | finds the one that does not belong to the group |
| Schatten / Shadow | finds the picture for a shadow |
| Reimwörter / Rhymes | finds the rhyme: Haus, Maus or house, mouse |
| Laute / Sounds | finds the word that begins with the same sound |
| Silben / Syllables | claps and counts the syllables |
| Spuren / Trails | follows a line with the mouse, a first step to writing |
| Plus und minus / Plus and minus | adds and takes away, first with pictures, then with numbers |
| Paare / Pairs | remembers where the same pictures are, with up to 16 cards |
| Labyrinth / Maze | leads the dog through a maze to the bone |
| Welches Bild fehlt? / Which one is missing? | solves a small sudoku with pictures |

A mission has five tasks, or three when they take longer (dots, painting, pairs, mazes). A task that is right at the
first try earns a bone. After a mistake the child tries again, without a bone. The bones are counted in
`~/.local/share/preschool/points`.

Each mission has seven levels, the stars in the menu show them. The last two change the task:
other things are in between when counting, dots are joined backwards, the fields to paint have small
sums, shadows are turned, the gap is in the middle of the pattern. The level follows the child: with
at most one mistake the next mission is harder, with almost only mistakes it is easier. A click
on the stars sets the level by hand.

The flag in the menu changes the language, and the program remembers it. At the first start it
takes the language of the system (`LANG`), or the one of `preschool -l de`.

The loudspeaker repeats the task. A mouse pointer that rests on a mission, a number or, where
the name matters, a picture says its name.

## Build and try

    tools/dev.sh                 # build and start in a window, needs only podman
    tools/dev.sh check           # test all missions, without a screen
    tools/dev.sh check-memory    # the same, looks for memory errors, too

With the development files of SDL2, SDL2_image, SDL2_mixer and SDL2_ttf on the PC: `make run`,
`make check`. A change of the content needs no new build.

`preschool -t FOLDER` saves a picture of each mission. `PRESCHOOL_SIZE=1366x768` sets the size
of the window and of the test.

To install, give `prefix` to both steps, as it is built into the program:

    make prefix=/usr FONT=/usr/share/fonts/ttf/LiberationSans-Bold.ttf
    make install prefix=/usr DESTDIR=...

## Change the content

- `data/de/items.txt`: the things, with their syllables, first sound and rhyme.
  `data/de/texts.txt`: the other spoken texts. The same in `data/en`: rhymes, sounds and
  syllables cannot be translated, so each language has its own.
- `tools/puzzles.py` makes the pictures to join and to paint from the other pictures, sorted by
  level: `data/dots.txt`, `data/paint.txt` and `data/paint`.
- `tools/pictures.sh` fetches missing pictures, `tools/art.py` draws the dogs and buttons.
- `tools/speech.py LANGUAGE VOICE.onnx` speaks missing texts with [Piper](https://github.com/OHF-Voice/piper1-gpl).
  Delete a file in `data/de/audio` to have it spoken again.
- **Your own voice**: replace a file in `data/de/audio` or `data/en/audio` by a recording with the same name.

Single short words sound unclear with this voice, so they are spoken with their
article, in English even as "Look, the bear." Listen
to every new text: "Klatsche die Silben" sounded like "dieselben".

## Ideas

- Videos as a reward for bones, or as a tile of their own in the menu.
- More missions:
  - Dice pictures: see at once how many, without counting
  - Take a number apart: 5 is 3 and 2
  - Hear the single sounds of a word and put them together
  - Left and right, above and below

## License

- Program, dogs, buttons and texts: MIT, see [LICENSE](LICENSE).
- `data/img`, `data/paint`, `data/dots.txt`: [Noto Emoji](https://github.com/googlefonts/noto-emoji) by Google, made smaller.
  Apache 2.0, see [data/img/LICENSE](data/img/LICENSE).
- `data/de/audio`: spoken with the Piper voice
  [de_DE-thorsten-medium](https://huggingface.co/rhasspy/piper-voices/tree/main/de/de_DE/thorsten/medium).
  The recordings behind it ([Thorsten-Voice](https://github.com/thorstenMueller/Thorsten-Voice))
  and its base voice are CC0. Do not use `thorsten-high`: its base voice "lessac" is not free.
- `data/en/audio`: spoken with the Piper voice
  [en_GB-cori-high](https://huggingface.co/rhasspy/piper-voices/tree/main/en/en_GB/cori/high),
  trained from scratch on [LibriVox](https://librivox.org) recordings in the public domain.

The dogs are our own characters. This project has no connection to any TV series.
