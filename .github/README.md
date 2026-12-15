<p align="center">
  <a href="https://rockslop.jayd.ml/"><img src="https://rockslop.jayd.ml/assets/images/favicon.svg" width="72" alt="rockslop"></a>
</p>

<h1 align="center">rockslop</h1>

<p align="center">
  <b>Unofficial <a href="https://www.rockbox.org/">Rockbox</a> Builds for Cheap MP3 Players</b><br>
  That you can buy new right now!
</p>

<p align="center">
  <a href="https://github.com/jaydens-tasty-slop/rockslop/releases"><b>Download rockslop</b></a> ·
  <a href="https://rockslop.jayd.ml/">Website</a> ·
  <a href="https://rockslop.jayd.ml/players/">Supported players</a> ·
  <a href="https://github.com/jaydens-tasty-slop/rockbox/issues">Report a bug</a>
</p>

Rockbox is open source custom firmware that turns your cheap MP3 player from something painful to something delightful to use. And these builds have like 300 games too. See [Why Rockbox](https://www.rockbox.org/wiki/WhyRockbox)

> [!NOTE]
> Rockbox is an old, mature project, but these ports are **100% vibecoded**. I haven't looked at the code, but most targets have hundreds of hours of bench testing and work well.

<p align="center">
  <a href="https://www.youtube.com/watch?v=4_XmC1UqO1U"><img src="https://img.youtube.com/vi/4_XmC1UqO1U/hqdefault.jpg" width="480" alt="YouTube video"></a>
</p>

## [rockslop features over Rockbox](https://rockslop.jayd.ml/features/)

* Bluetooth support!
* Over 300 new plugins! (mostly ports)
* Run a language model on your MP3 player!

Rockslop adds player support, as well as a collection of themes for each player. I also lost my mind and had an LLM port over 300 games to rockbox. Enjoy!

[See more](https://rockslop.jayd.ml/features/)

## [Supported players](https://rockslop.jayd.ml/players/)

<table>
  <tr>
    <td align="center" width="20%"><a href="https://rockslop.jayd.ml/players/yp3/"><img src="https://rockslop.jayd.ml/assets/images/yp3/yp3_marketing.jpg" height="150" alt="YP3"><br><b>YP3</b></a><br>🟢 Released</td>
    <td align="center" width="20%"><a href="https://rockslop.jayd.ml/players/yp3-s/"><img src="https://rockslop.jayd.ml/assets/images/yp3-s/yp3-s_marketing.jpg" height="150" alt="YP3-S"><br><b>YP3-S</b></a><br>🟢 Released</td>
    <td align="center" width="20%"><a href="https://rockslop.jayd.ml/players/yp3-a/"><img src="https://rockslop.jayd.ml/assets/images/yp3-a/yp3-a_marketing.jpg" height="150" alt="YP3-A"><br><b>YP3-A</b></a><br>🟢 Released</td>
    <td align="center" width="20%"><a href="https://rockslop.jayd.ml/players/ts17/"><img src="https://rockslop.jayd.ml/assets/images/ts17/ts17_marketing.jpg" height="150" alt="TS17"><br><b>TS17</b></a><br>🟡 In development</td>
    <td align="center" width="20%"><a href="https://rockslop.jayd.ml/players/ts28/"><img src="https://rockslop.jayd.ml/assets/images/ts28/ts28_marketing.jpg" height="150" alt="TS28"><br><b>TS28</b></a><br>🟡 In development</td>
  </tr>
</table>

### OPEN CHALLENGE: Give me a player and I'll sic an LLM on it

If you give me a player that

1. We can get into download mode or has firmware dumps and a way to flash them, and
2. Has a documented boot ROM

Reach out at rockslop@jayd.ml and maybe I'll try and add support. No promises!

## How to install

1. Confirm your player is supported, see [supported players](https://rockslop.jayd.ml/players/)
2. [Download rockslop](https://github.com/jaydens-tasty-slop/rockslop/releases)
3. Insert a high quality SD card
4. Follow on screen instructions
5. Rock out ;)

rockslop-flasher can return you to stock whenever you want

<details>
<summary><b>Before you flash</b></summary>

```
/*
* Your warranty will be VOID after installing a custom ROM.
*
* Get notified yourself that I am not responsible for bricked devices, dead SD cards,
* thermonuclear war, or you getting fired because the alarm app failed.
* Please do some research if you have any concerns about features included in this ROM
* before flashing it!
* YOU are choosing to make these modifications,
* and if you point the finger at me for messing up your device,
* I will laugh at you.
*/
```

</details>

## Something went wrong!

If something isn't working, please open an issue on [GitHub](https://github.com/jaydens-tasty-slop/rockbox/issues)! Don't bother the rockbox folks, since these are unofficial builds.

## About

I love rockbox but thought it was a shame there was no in-production, cheap MP3 players supported.

One day I decided to plug a cheap MP3 player into my computer and ask an LLM to reverse engineer it to port Rockbox. Things spiralled from there.

See my [blog post](https://jayd.ml/2026/11/14/rockbox-on-yp3.html) for more details on how these ports happen.

The goal of this project is that every cheap mp3 player that could run Rockbox can, through the power of agents with infinite patience. I don't let pesky things like "reading the code the agent spits out" slow me down around here, but I do aim to make it prove to my satisfaction that it works before releasing it.

My philosophy is that a vibecoded port is better than no port, and I don't think anyone would have done this otherwise. This probably makes upstreaming these changes a non-starter.

Huge thanks to every single Rockbox contributor over the years! 