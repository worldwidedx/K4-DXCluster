# K4-DXCluster

See live DX spots on the Elecraft K4 front display and an optional HDMI monitor. Tap a callsign on the panadapter to tune its receiver, or press and hold for the frequency, spotter and comments. The app runs on the radio and feeds both displays from one cluster connection. No external PC is required.

**v1.2.0 · Elecraft K4 R40**

[Signed USB installer](https://github.com/worldwidedx/K4-DXCluster/releases/download/v1.2.0/K4-DXCluster-Install.zip) · [SHA-256 checksum](https://github.com/worldwidedx/K4-DXCluster/releases/download/v1.2.0/K4-DXCluster-Install.zip.sha256) · [USB instructions](installer/USB.txt) · [Operating guide](APP.md)

## What's new in v1.2.0

### Full-screen spot list on HDMI

Keep the front LCD free for normal radio operation while the external monitor shows your filtered spots. Scroll with the mouse wheel. Use the front panel for tuning, spot details, filters and connection controls.

![Full-screen DX Cluster list showing UTC, callsign, frequency, mode, spotter, state, DX country, comments and age](results/app-r40/external-list.png)
*The 1920 × 1080 external display with sample spots.*

1. Set the K4 external monitor to panadapter mode. If WSPR or WorldView is using the monitor, select **K4 default** in WorldView display options and save first.
2. Open **Fn → DX CLUSTER → Display**, choose **DX Cluster** and tap **Save settings**.
3. Close the panel to return to the radio. The K4 remembers your choice across restarts.

To restore the external panadapter with callsign labels, choose **K4 default** and save.

### Easier custom cluster setup

Open **Fn → DX CLUSTER → Nodes → + New**. The host field now strips `http://`, `https://` and trailing slashes. Enter the port separately and leave out any web page path.

| Field | Example |
| --- | --- |
| Node name | POTA |
| Host name or IP | `http://pota-cluster.iz2lsc.eu/` |
| Port | `7373` |

Tap **Save settings** or **Save and switch**. The example saves as `pota-cluster.iz2lsc.eu:7373`. The header updates immediately, and **Nodes** opens the correct page and highlights the saved entry. Searches and filters stay active unless they hide the entry. Reopening **Nodes** brings the selected custom cluster back into view.

## First installation

K4-DXCluster is an independent add-on for **R40**. It installs on the internal drive and leaves the radio firmware in place. Back up your settings before installing.

1. Download **K4-DXCluster-Install.zip** and **K4-DXCluster-Install.zip.sha256** from the [v1.2.0 release](https://github.com/worldwidedx/K4-DXCluster/releases/tag/v1.2.0). Verify the ZIP against the checksum.
2. Extract the ZIP to the top level of a writable, bootable **SystemRescue amd64** drive. Keep the extracted `K4-DXCluster` folder intact.
3. Connect a keyboard and external monitor. Follow the [boot USB instructions](installer/USB.txt) to install and restart the radio.
4. Open **Fn → DX CLUSTER → Nodes**. Choose a node or add your own, enter your callsign and tap **Connect**. Enable **Connect at startup** if you want automatic login.

## Working with spots

![Horizontal callsigns and frequency lines on both K4 panadapters](results/app-r40/dual.png)

- **Panadapter** — A thin line connects each callsign to its frequency. New spots appear brightest. As the usable area shrinks, the oldest labels disappear first. Up to 25 labels fit on a single pane or 12 per pane in dual mode.
- **Spots** — Scroll through matching stations, pause the list to read comments or tap a row for details.
- **Location** — Select the countries, US states or Canadian provinces where you want a station to have been heard. State and province filtering depends on the data supplied by the cluster.
- **Lists & log** — Watch or ignore callsigns and import an ADIF log from the front USB port to identify worked calls.
- **Raw feed** — Inspect what the node sent before filters were applied.

![Spots list showing frequencies, spotters, comments and age](results/app-r40/spots.png)

## Front USB updates and removal

To update from **v1.1.0 or v1.1.1**, verify the checksum and leave **K4-DXCluster-Install.zip** zipped at the top level of a single-volume FAT32 drive. Insert it in the front USB port and open **Fn → DX CLUSTER → Spots → Update from USB**. Confirm v1.2.0 and tap **Install update** while in receive.

Leave the drive connected until the front display restarts. The cluster connection closes and remote audio may disconnect. **Restart the K4 normally once to load v1.2.0 on HDMI.** Saved settings, custom nodes, favorites and Fn positions stay in place. Reload any ADIF log after the restart.

To remove the app, choose **Spots → Uninstall → Uninstall DX Cluster**. Your settings and other Fn apps stay in place.

Custom node saving was tested on a K4 running R40. Installer and rollback tests use temporary filesystems. A full update from a physical front USB drive remains unverified.
