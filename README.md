# K4-DXCluster

See live DX spots on the Elecraft K4 front display and external HDMI panadapter. Tap a callsign to tune the corresponding receiver, or press and hold for the frequency, spotter and comments. The app runs on the radio and feeds both displays from one cluster connection.

**v1.1.1 · Elecraft K4 R40**

[Download the signed installer and checksum](https://github.com/worldwidedx/K4-DXCluster/releases/tag/v1.1.1) · [USB instructions](installer/USB.txt) · [Operating guide](APP.md)

**New in v1.1.1** — Callsigns now appear when the external display is set to panadapter only. Single and dual panes use the same filters and Main/Sub selections as the front LCD. Each display places labels according to its own waterfall height. Click a spot to tune or right-click for details.

![Horizontal callsigns and frequency lines on both K4 panadapters](results/app-r40/dual.png)

## First installation

K4-DXCluster is an independent add-on for **R40**. It installs on the internal drive and leaves the radio firmware in place. Back up your settings before installing.

1. Download **K4-DXCluster-Install.zip** and **K4-DXCluster-Install.zip.sha256** from the [release](https://github.com/worldwidedx/K4-DXCluster/releases/tag/v1.1.1). Verify the ZIP against the checksum.
2. Extract the ZIP to the top level of a writable, bootable **SystemRescue amd64** drive. Keep the extracted `K4-DXCluster` folder intact.
3. Connect a keyboard and external monitor. Follow the [boot USB instructions](installer/USB.txt) to install and restart the radio.
4. Open **Fn → DX CLUSTER → Nodes**. Choose a node or add your own, enter your callsign and tap **Connect**. Enable **Connect at startup** if you want automatic login.

## Working with spots

- **Panadapter** — A thin line connects each callsign to its frequency. New spots appear brightest. As the usable area shrinks, the oldest labels disappear first. Up to 25 labels fit on a single pane or 12 per pane in dual mode.
- **Spots** — Scroll through matching stations, pause the list to read comments or tap a row for details.
- **Location** — Select the countries, US states or Canadian provinces where you want a station to have been heard. State and province filtering depends on the data supplied by the cluster.
- **Lists & log** — Watch or ignore callsigns and import an ADIF log from the front USB port to identify worked calls.
- **Raw feed** — Inspect what the node sent before filters were applied.

![Spots list showing frequencies, spotters, comments and age](results/app-r40/spots.png)

## Front USB updates and removal

To update from v1.1.0, leave **K4-DXCluster-Install.zip** zipped at the top level of a single-volume FAT32 drive. Insert it in the front USB port and open **Fn → DX CLUSTER → Spots → Update from USB**. Check the displayed versions before tapping **Install update**.

The front display restarts and the cluster connection closes. Remote audio may disconnect. **Once the update finishes, restart the K4 normally once to load v1.1.1 on HDMI.** Saved settings and Fn positions stay in place. Reload any ADIF log after the restart.

To remove the app, choose **Spots → Uninstall → Uninstall DX Cluster**. Your settings and other Fn apps stay in place.

The K4 verified this release’s signature and loaded the app. Package and rollback tests passed on temporary filesystems. A complete update from a physical front USB drive still needs verification.
