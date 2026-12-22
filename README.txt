AUTO RICKSHAW RAJA - The Streets of Rangpur
An Indian auto-rickshaw open-world taxi game for the Xbox 360 (homebrew)
=======================================================================

WHAT THIS IS
  A bare-metal Xbox 360 homebrew game built with the open-source Free60
  libxenon SDK. It boots through XeLL (the Linux/homebrew loader that is
  installed on JTAG and RGH consoles). It does NOT run on an unmodded
  console and it is not an XEX, so it cannot be started from Aurora/FSD
  as a game title.

HOW TO PLAY IT ON A JTAG / RGH CONSOLE
  Option A - USB stick (easiest)
    1. Format a USB stick as FAT32.
    2. Copy xenon.elf to the ROOT of the stick.
    3. Plug it into the console. Power the console on by pressing the
       EJECT button (not the power button). This boots XeLL.
    4. XeLL finds xenon.elf and starts the game automatically.

  Option B - Burned disc
    1. Burn AutoRickshawRaja.iso to a DVD-R/CD-R as a normal data disc
       (ImgBurn: "Write image file to disc").
    2. Put it in the tray, boot XeLL (eject button) - XeLL scans the DVD
       drive and boots xenon.elf from the disc.

  If your console boots straight to Aurora: some NAND images have XeLL
  on the eject button, others ship "XeLL Launch" as an XEX you can start
  from the dashboard. Either way XeLL will pick up xenon.elf.

CONTROLS (wired or wireless controller)
  RT ............ accelerate         LT .......... brake / reverse
  Left stick .... steer              B ........... handbrake (drift!)
  A ............. pick up / drop off / refuel / enter garage
  X ............. HORN  (scares cows out of the road)
  Y ............. camera (chase / far / driver seat)
  Right stick ... look around        BACK ........ city map
  LB / RB ....... change radio (Filmi Sitar FM / Bhangra Beats / off)
  START ......... pause

HOW TO PLAY
  * Passengers wait on the footpaths under floating diamonds. Stop next
    to them and press A. Drive to the pulsing red beam, stop, press A.
  * Fare = meter + time tip + stunt tip. Their mood bar matters!
      Commuter   - normal
      Office Babu- in a hurry, tight timer, good tips
      Aunty-ji   - pays well but HATES bumps and stunts ("Hai Ram!")
      College Bro- LOVES stunts and speed, hates slow driving
      Tourist    - pays double
      Film Star  - (after you rank up) huge fare, very picky
  * Stunts: NEAR MISS (whizz past traffic), TWO WHEELS (hard turns at
    speed - don't overdo it or you tip over!), DRIFT KING (handbrake),
    AIRTIME (speed breakers), COW DODGE. Chain them for combos.
  * Holy cows wander the roads. Honk! Sitting cows rarely care.
  * Potholes and speed breakers upset passengers.
  * Watch your CNG gauge - refill at CNG pumps (blue on the map).
  * Pappu Auto Works (orange) sells engine, tyres, horns (pressure horn,
    musical horn), bigger tank, soft shocks and paint jobs - including
    the TIRANGA and the DISCO AUTO.
  * Each shift runs 7:00 to 22:00 with rush hours (fares x1.5) and
    sudden monsoon showers (fares +30%). At night Seth-ji wants his
    auto rent - it goes up every day. Miss it twice and it's game over.
  * Collect 40 marigold garlands hidden around the city and beach.
  * Climb the ranks: Naya Driver -> Gully Driver -> Chowk Champion ->
    Road Raja -> Auto Samrat -> AUTO RAJA.
