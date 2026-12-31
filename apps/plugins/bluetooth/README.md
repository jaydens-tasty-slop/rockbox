# Plugins between two players

A game for two is a folder here with its rules, one play screen and a
`struct mp_game`. The layer does the rest: finding the other player, the room
with the options, pausing while the link is away, the result and a rematch.
`pong/` is the example.

| File | What |
|---|---|
| `firmware/export/player_link.h` | the link itself; games don't use it directly |
| `multiplayer/mp_session.h` | messages, seed, who is host; no drawing |
| `multiplayer/mp_lobby.h` | `mp_run()` and all screens around the game |
| `multiplayer/mp_name.h` | the name others see, shared by all these plugins |
| `multiplayer/mp_board.h` | a board of squares or lines: the cursor, taps, marks |

## A game

    static const struct mp_game game = {
        .id = "chess", .version = 1, .texts = &bluetooth_texts,
        .title = BT_CHESS, .help = BT_CHESS_HELP,
        .options = options, .option_count = ARRAYLEN(options),
        .play = &play_screen, .start = begin, .message = take_message,
        .local_label = BT_TWO_HERE, .computer_label = BT_PLAY_COMPUTER,
    };

    enum plugin_status plugin_start(const void *parameter)
    {
        (void)parameter;
        return mp_run(&game);
    }

- `start()` sets up a new match from `mp_chosen(option)`, `mp_moves_first()`
  and `mp_seed()` (the same number on both sides).
- `mp_send()` a move. It arrives once and in order, also when the link breaks
  meanwhile, so a game of turns needs no code for that. It returns false when
  8 are waiting or the message is too long (`mp_message_max()`, 200 bytes at
  least). A game of turns never has 8 waiting: play pauses without the link.
  Who can send more keeps it and tries again from `tick()`.
- `mp_send_latest()` is for what is soon out of date, like a bat's place.
- `message()` gets what the other one sent. Check it as you would a file from
  the card: size, ranges, and that the move is legal now.
- In a local match (`mp_is_local()`) nothing is sent, and the game moves for
  both sides; with `mp_against_computer()` it plays the second one itself.
  Leave out a label for what the game doesn't have.
- At the end both sides call `mp_show_result()` with the ids of two texts.
  `mp_show_result_soon()` leaves the last move to be seen first; until then
  `mp_is_over()` says that no more moves count, and `mp_headline()` who won.
- The play screen gives Back and Menu to `mp_ask_to_leave()`. One that is
  played in real time sets `.game_keys`, too (`../lib/ui/README.md`): Menu and
  Back on the YP4 and M7 are A and B then, and the centre held asks to leave.
- `.starts_at_once` skips the room, for what isn't a match (a chat).
- `.plays_on` keeps the play screen while the link is away. For what people do
  on their own, like drawing; show `mp_is_paused()` in it.
- Raise `.version` when messages or rules change. Two versions don't play.

The texts of all these plugins are in `lang/`, one file for each language; how
that works is in `../lib/ui/README.md` under "Languages". A text belongs to the
plugins named in `user:`, and to all of them with `core`. A new plugin defines
`TEXTS_FOR_rockname` before its includes. In English on purpose: what goes to
the other player or into a file, and what is spoken.

Add `folder:rockname` to `PLUGINS` (below its `#ifdef` if it can't be played
alone: no real player has a link yet), a `SOURCES` file in
the folder and `rockname,bluetooth` to `../CATEGORIES`.

## Trying it

    tests/two_sims.sh bluetooth/btpong.rock OUT SIM1 'SCRIPT1' SIM2 'SCRIPT2'

plays two simulators against each other with scripted keys and touches
(`tests/simkeys.c` has the words) and puts the screenshots side by side.
`LOSE1=3000` breaks the link every 3 s, `ROCKBOX_LINK_DELAY=100-300` makes it
slow: every game should be played once with both.

`RECORD=1` writes what each simulator plays to `OUT/player1/sound.raw`.

`make -C tests test` tests the link and the session between processes, no simulator
needed.

## Rockie Talkie

`talkie/` sends the microphone: IMA ADPCM at 11025 Hz, 31.9 ms in a packet of
183 bytes that decodes on its own, 47 kbit/s with the session's header. Its
plain C parts (`adpcm`, `resample`, `packet`, `jitter`, `voice`, `talk`) are
tested by `make -C tests test`; `conversation.c` joins them, `sound.c` has the
microphone and the speaker, `talkie.c` the screen.

The simulator has no recording. `ROCKIE_MICROPHONE=/microphone.raw` names a
file on its card (44.1 kHz, mono, 16 bits, no header) that is played into the
talk once. For two different ones, put them into `OUT/player1/simdisk` and
`OUT/player2/simdisk` before `two_sims.sh` runs. Set `RECORD=1`, too: SDL's
dummy sound plays too slowly, and then the talk seems to lose packets.

## Clicker

`clicker/` makes the player a keyboard, media remote and mouse for a computer,
phone or TV (`rb->bt_remote`, bt_remote.h). It doesn't use `multiplayer/`
except for the player's name. `clicker.c` gets it connected; what it does then
are the pages of the USB remote control (`../remote/`, with a README).
`tests/clicker_sim.sh` runs it in a simulator with a virtual computer that
lists what arrived.
