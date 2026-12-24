# Mug Clock

Shows the clock callouts of the map you are on, on top of Dead by Daylight. It reads the map's name off the screen when a match starts.

![The three looks](res/looks.png)

## Download

### [Download MugClock.exe](https://github.com/shujaly/Mug-Clock/releases/latest/download/MugClock.exe)

For Windows 11, 7 MB. That one file is everything, there is no installer.

1. Click the link above. If your browser says the file isn't commonly downloaded, choose **Keep**.
2. Move the file to a folder where it can stay, for example `Documents\Mug Clock`. It saves its settings next to itself.
3. Double-click it. If Windows shows a blue "Windows protected your PC" window, click **More info**, then **Run anyway**. It does that with new apps that aren't signed.
4. Pick how the clock looks and where it goes, then close the window. Mug Clock keeps running as an icon next to the Windows clock.
5. Start a match. The clock comes up by itself.

Tick **Start With Windows** if you want it there every time.

**To update:** click **Quit** in its window, then replace the file with the new one. Your settings stay.

**To remove it:** untick **Start With Windows**, click **Quit** and delete the folder.

## Use

- The clock goes away in menus and comes back when you play on.
- Missing, or started in the middle of a match? Tap Tab once, the match details say the map too. If it is ever wrong, hold Tab for a second.
- F8 shows or hides it. You can change the key.
- Don't want the map's name on it? Untick **Show Map Name** in the settings.
- To open the settings, double-click the file again, or click its icon next to the Windows clock. While they are open, drag the clock to move it and scroll on it to resize it.

## If the clock doesn't show up

- The game has to be in English, and in a window or borderless.
- If the settings say "Add English To Windows", open Windows Settings > Time & language > Language & region, click **Add a language** and add English.
- On an ultrawide screen, open the match details once per match.
- If Windows blocks the file and there is no **Run anyway**, Smart App Control is on. It blocks apps that aren't signed.

## What it looks at

Only the game's picture and the mouse pointer. It never touches the game, its files or its memory. All of the code is here.

## Build it yourself

Run `build` with the Visual Studio 2022 Build Tools installed. That makes `MugClock.exe`.

## Credits

The clocks are from Merlin's "Fog Companion Standardized Callouts" v3.
