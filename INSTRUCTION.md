# emocar — how to use your car

The car has a small screen with a face. The face changes with how the car moves. This guide
covers everything you do as an owner: put the car on your WiFi, change its faces, tune when
each face shows, update it, and move it to another WiFi.

Building or flashing a car is in [README.md](README.md).

## What you need

- The car and its **QR sticker** (it holds the car's name, e.g. `emocar-5674`).
- A **2.4 GHz WiFi** and its password. The car can't see 5 GHz-only networks.
- **Chrome** on an Android phone or a PC, on the same WiFi as the car.

| | Android phone | PC | iPhone / iPad |
|---|---|---|---|
| First WiFi setup | yes | yes | yes |
| The emocar Page (faces, settings, updates) | Chrome | Chrome | no |

## The faces

| Face | Shows when |
|---|---|
| Normal | nothing else applies |
| Happy | you pick the car up and hold it |
| Dizzy | you shake it hard, or it spins one way for 5 seconds; stays 2 seconds after |
| Fast | it drives on a floor (steady vibration). **Off on new cars**: turn it on in Settings |

Dizzy beats Happy, Happy beats Fast, Fast beats Normal.

**Switch the car on while it sits still on a table or the floor.** It measures its sensor
in the first seconds; a car held in the hand waits until you put it down.

## 1. Put the car on your WiFi

Do this once per WiFi. A car with no WiFi it can join opens its own setup hotspot: the
screen shows a QR code, an arrow and a phone for 5 seconds, then the face comes back. The
hotspot stays open until the setup is done.

1. **Scan the QR sticker** with the phone's camera and join the WiFi it offers. That is the
   car's own setup hotspot.
   - From a PC: join the WiFi `emocar-xxxx` (the name on the sticker), password
     `emocar-setup`.
2. Open **http://192.168.4.1** in the browser. The page may not open by itself.
   - The phone may say this WiFi has no internet: stay connected.
3. Tap your home WiFi in the list, type its password, press **Connect**. It takes up to
   15 seconds.
4. The page says **Done!** and shows the car's IP (e.g. `192.168.1.22`). Tap the
   touch pad three times to see it on the car's screen.
5. The hotspot closes a few seconds later and the phone goes back to your own WiFi. Then
   press **Open the emocar Page**: it opens the Page already pointed at your car.

If the join fails, the page says why:

| Message | What to do |
|---|---|
| Can't find "…" | check the name; make sure it is a 2.4 GHz WiFi |
| "…" refused the password | retype the password (**Show password** helps) |
| No answer from "…" | wrong password, a 5 GHz-only WiFi, or the car is too far from the router |

The car remembers the WiFi and joins it by itself every time it is switched on.

## 2. Open the Page

The Page is where you change the car: **https://sangnnbs.github.io/emocar/**

1. Open it in Chrome, on a phone or PC that is on the **same WiFi as the car**.
2. Type the car's IP and press **Connect**. (Skip this if you came from the setup page's
   button.)
3. The first time, Chrome asks to let the page reach devices on your local network: choose
   **Allow**.
4. A green dot and `connected · <address> · fw <version> · state <face>` mean it works.

The Page remembers the address for next time. **EN | VI** at the top switches the language.

**Finding the IP later.** The car shows it for 5 seconds each time it joins the WiFi, so
switch the car off and on and watch the screen. You can also type the car's name, `emocar-xxxx`
(on the sticker), instead of the IP if your network supports it, or look the car up
in your router's device list.

## 3. Change a face

1. On the Page, under **States**, press **Change GIF** on the face you want to replace.
2. Press **Choose GIF** and pick a GIF file from your phone or PC.
3. Adjust the preview. It shows exactly what the car's screen will show.
   - **scale**, **zoom**, **pan**: drag the preview to move it, scroll to zoom,
     double-click to reset.
   - **threshold**, **invert**, **dither**: how the GIF's colours turn into the screen's
     black and white.
4. Press **Send to car**. The car shows `UPDATING` for a moment, then plays the new face.

A face holds up to **150 frames**; the Page refuses a longer GIF before sending. The GIF is
kept only on the car, and it stays through power-offs and updates.

## 4. Tune when a face shows

Press **Settings** on Dizzy, Happy or Fast. (Normal is always on and has no settings.)

- **On / Off** switches the face. An off face is skipped: e.g. with Happy off, a held car
  shows Normal.
- The sliders set how easily the face triggers: how hard and how many shakes for Dizzy,
  how much tilt for Happy, the floor type for Fast.
- The **Live** meter shows what the car feels right now. Shake, lift or drive the car and
  watch it while you move the sliders.
- **Advanced** opens the finer settings. **Defaults** fills in the original values.
- Nothing changes until you press **Apply**. `Not applied yet` turns into
  `✓ Saved on the car`; the car keeps the values when switched off.

## 5. Update the car

1. On the Page, under **Firmware**, pick a version. The list marks `latest` and
   `installed`.
2. Press **Update**. It takes about half a minute; the car's screen shows `UPDATING` and
   a percentage, then the car restarts. Keep it switched on and near the router.
3. The Page says `updated to <version>` when it is done.

Faces, settings and the saved WiFi are kept. If the new version does not start, the car goes
back to the one it had. Picking an older version asks first: state settings may go back to
their defaults.

## 6. Move the car to another WiFi

The car remembers **one** WiFi. To use it somewhere else:

1. **Switch the car on at the new place** (off and on again if it was already running).
2. It looks for the old WiFi for 15 seconds, then the screen shows the QR picture and the
   setup hotspot opens.
3. Set it up as in [step 1](#1-put-the-car-on-your-wifi) with the new WiFi.

The new WiFi replaces the old one, so back at the first place you do the setup again.

- A car that stays switched on while it travels keeps looking for the old WiFi and never
  shows the QR picture. Switch it off and on.
- To skip the 15 second wait, press **Forget WiFi** on the Page before you leave. The car
  opens its setup hotspot right away, and at every switch-on until it is set up again.
- Changed your WiFi password, or got a new router? The same steps apply.

## What the screen says

A message stays for about 5 seconds, then the face comes back.

| Screen | Meaning |
|---|---|
| a QR code, an arrow, a phone | setup hotspot is open: do [step 1](#1-put-the-car-on-your-wifi) |
| `SCAN QR` + `join failed` | the WiFi you picked didn't work; the setup page says why |
| an arrow into a tray | receiving a face: don't switch off |
| `UPDATING` `firmware` + percent | receiving firmware: don't switch off |
| a tick inside a round arrow | firmware received, the car restarts |
| a WiFi sign | the car is joining a WiFi: the saved one, or the one you just picked |
| a crossed-out WiFi sign | WiFi was switched off |
| `UPDATE FAILED` | firmware was refused; the car keeps its version. Try again |
| `GYRO ERROR` | the motion sensor doesn't answer: a hardware fault, the car needs repair |

## Problems

| Problem | Try |
|---|---|
| Scanning the QR does nothing | the hotspot `emocar-xxxx` is open only when the car has no WiFi it can join. If the car is on its saved WiFi, press **Forget WiFi** on the Page. Otherwise switch the car off and on and wait 15 seconds for `SCAN QR` |
| `192.168.4.1` doesn't load | check the phone is still on the `emocar-xxxx` WiFi; turn mobile data off for a moment |
| My WiFi isn't in the list | press **Scan again**, move closer to the router, or type the name by hand. 5 GHz-only networks never appear |
| Page: `not connected — … is not answering` | the car is off, on another WiFi, or its IP changed. Check the IP on the car's screen; make sure phone and car are on the same WiFi (not a guest network) |
| Page: `press Connect, then Allow local network access` | press **Connect** and choose **Allow** |
| Page: `local network access is blocked` | lock icon in the address bar → Site settings → Local network → Allow, then reload |
| Page: `no emocar at …` | that address is another device: check the IP |
| The IP keeps changing | type the car's name, `emocar-xxxx`, instead, or reserve the car's IP in your router |
| The face never changes | put the car down and switch it off and on while it sits still; check the face is **On** in Settings |
| Dizzy or Happy trigger too easily, or never | tune them in [Settings](#4-tune-when-a-face-shows) with the Live meter |
| Update: `the upload did not finish` | the car keeps its version. Move closer to the router and press **Update** again |
| Update: `the car has not come back` | check the car's screen. Switching it off and on brings the previous version back |

## FAQ

### WiFi

**Can the car remember two WiFis, e.g. home and office?**
No, only one. Each new setup replaces the last one. At the other place, do
[step 6](#6-move-the-car-to-another-wifi) again.

**I'm travelling and have no home WiFi. Can I still change the car?**
Yes, with a phone hotspot. Set the hotspot to the 2.4 GHz band, set the car up on it as in
[step 1](#1-put-the-car-on-your-wifi) from a second phone or a PC, then open the Page on a
device that is joined to the same hotspot.

**Does the car work at a school, office or hotel WiFi?**
Usually not. A WiFi that asks for a username, or opens a login page, can't be joined. Guest
and hotel networks often stop devices from reaching each other, so the Page can't find the
car even when it joined. Use a phone hotspot there.

**My router has one name for 2.4 GHz and 5 GHz. Is that a problem?**
No. The car joins the 2.4 GHz part by itself. Only a WiFi that is 5 GHz and nothing else
fails.

**The WiFi is 2.4 GHz and the password is right, but the car never joins.**
- Move the car next to the router for the setup: its antenna is small.
- The password must be 8 to 64 characters; leave it empty only for an open WiFi.
- If the router uses channel 12 or 13, set it to a channel from 1 to 11. Channel 13 is
  suspected of making the car miss the WiFi.

**I changed my WiFi password, or got a new router.**
The car can't join any more. Switch it off and on, wait 15 seconds for the QR picture, and set
it up again.

**The router was restarted, or the car went out of range and came back.**
Nothing to do: a running car rejoins its WiFi by itself. The IP may be a new one.

**I lost the QR sticker.**
You don't need it. Join the WiFi named like the car (tap the touch pad three times and the
screen shows the name), password `emocar-setup`, and open `http://192.168.4.1`. The password and the
address are the same for every car.

**Does the car need the internet?**
The car never uses the internet. It only needs to be on the same WiFi as your phone or PC.
The phone or PC needs the internet to open the Page.

**Does the car work with no WiFi at all?**
Yes. The faces react to movement with or without WiFi. WiFi is only for changing faces,
settings and firmware.

**Does WiFi use the battery?**
Yes, the radio takes about half of it, and for now it can't be switched off. A touch pad
that turns WiFi on and off is planned, not built yet.

### The Page

**Why only Chrome?**
The Page lives on the internet and has to reach a device inside your home network. Chrome
can ask you for that permission; Safari and every browser on iPhone and iPad can't.

**I pressed Block when Chrome asked about the local network.**
Lock icon in the address bar → Site settings → Local network → Allow, then reload the Page.

**I have two cars. How do I switch between them?**
Each car has its own name and IP. Type the other car's IP or name and press **Connect**. The Page
remembers the last one you connected to.

**Can someone else change my car?**
Anyone on the same WiFi who knows the car's address can: the car has no password of its
own. Don't put the car on a WiFi you share with strangers.

**Is my WiFi password safe?**
It is saved on the car only and never sent anywhere else. **Forget WiFi** erases it.

**Can I rename the car?**
Not yet. Renaming is still in development and is not in a released version. It will be
done over USB before the car is closed, not from the Page, and a renamed car will need a
new sticker.

### Faces and settings

**Which GIFs work?**
Any GIF up to 150 frames. The screen is small and black-and-white, so simple shapes with
strong contrast look best. Use **zoom** and **pan** to keep only the part that matters,
e.g. the eyes.

**My face looks like a white or black blob.**
Move **threshold** until the shape appears, try **invert**, or pick a **dither**.

**Can I get back the face the car came with?**
No. Sending a GIF replaces the face for good, so keep your GIF files. You can still open
the face that is on the car and adjust it again.

**Can two faces use the same GIF?**
Yes, send it once to each face.

**What do I lose with Forget WiFi, an update, or switching off?**

| | Faces | Settings | Saved WiFi |
|---|---|---|---|
| Switching off | kept | kept | kept |
| Forget WiFi | kept | kept | erased |
| Update to a newer version | kept | kept | kept |
| Update to an older version | kept | may go back to defaults | kept |

**Happy shows while the car is just driving, or Dizzy shows when I pick it up.**
Open that face's **Settings**, move **Tilt needed** (Happy) or **How hard** (Dizzy) to the
right, watch the Live meter while you repeat the move, and press **Apply**.

**Fast never shows.**
It is off on new cars: switch it **On** in its Settings. On carpet or a bed, slide
**Floor** toward **Carpet**. Fast never shows while the car is in a hand.

**The face doesn't react when I switch the car on in my hand.**
The car measures its sensor at switch-on and waits until it is still. Put it down for a
few seconds; after that it reacts.
