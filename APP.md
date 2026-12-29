# K4-DXCluster

See live DX callsigns on the Elecraft K4 front LCD and external panadapter. Tap a label to tune the corresponding receiver or hold it for details. One cluster connection feeds both displays. The app runs on the radio without an external PC.

[Download the signed R40 installer and checksum](https://github.com/worldwidedx/K4-DXCluster/releases/latest) · [USB instructions](installer/USB.txt)

Open **Fn → DX CLUSTER**. The app takes the first unused position from the left.

On **Spots**, drag the right-hand scrollbar, use the mouse wheel over the list, or tap **Previous** and **Next**. The bar appears when more than ten stations match. **Pause** lets you browse a fixed list while new spots continue to arrive.

For future updates, put a newer signed **K4-DXCluster-Install.zip** at the top level of a FAT32 drive. Leave it zipped. Insert the drive in the front port and open **Spots → Update from USB**. Review the versions, then tap **Install update**. The front display restarts. Saved settings and Fn slots stay in place. Reload any ADIF log after the restart.

To remove the app, open **Spots → Uninstall** and choose **Uninstall DX Cluster** while in receive. **Cancel** or **Back** leaves the app installed. Removal keeps your settings, the shared k4user account and other Fn apps. It restarts the front display. If DX Cluster owns the Fn row and no other apps use it, removal also restarts the radio service.

## External panadapter

### Full-screen spot list (v1.2.0)

![Full-screen HDMI spot list with sample reports](results/app-r40/external-list.png)

Set the K4 external monitor to panadapter mode. If WSPR or WorldView is using the monitor, first select **K4 default** in WorldView display options and save.

On the front panel, open **Fn → DX CLUSTER → Display**, select **DX Cluster** and tap **Save settings**. Close the panel to return to the radio. The monitor shows the filtered spots from the same connection. Scroll with the mouse wheel. Use the front panel for spot details, tuning, filters and connection controls.

The choice is saved even without a separate monitor. To restore the external panadapter with callsign labels, select **K4 default** and tap **Save settings**. This is also the initial setting.

### Panadapter labels

Starting with v1.1.1, select the K4's external panadapter mode and connect to a node on the front LCD. The HDMI display follows the same filtered spots, watch list, worked status and MAIN/SUB preferences. It places the labels using its own panadapter geometry and waterfall height. Click a callsign to tune that pane's receiver or right-click for spot details.

Manage the connection and filters on the front LCD. If you update from v1.1.0 or v1.1.1 using the front USB port, restart the K4 normally once after the update so the external display loads v1.2.0.

## Choosing a node

1. Open **Fn → DX CLUSTER → Nodes**. Tap a row to select a server. Search by name, host, port or type. The **All nodes** control cycles through all entries, favorites and custom nodes. Use **+ New** to add a server. Enter its host, port and a short name. The host field removes `http://`, `https://` and trailing slashes. Leave out any web page path and enter the port separately. Tap **Favorite** for quick access.
2. Enter your login callsign. Choose **Connect** to save and log in. This is plain Telnet with callsign-only login. The app has no password field.
3. Choose **Save settings** to retain edits. **Nodes** highlights the new entry on its page and clears any search or filter that would hide it. **Save and switch** reconnects an active session if the selected endpoint or login changed. **Close** discards unapplied edits. Startup connection defaults to off. The optional extended format also requires reconnection when changed.
4. **Disconnect** stops retries and clears spots. Turning off MAIN or SUB only hides that pane's overlay. The startup preference is independent of the current connection.

The [32-entry starting directory](directory.h) uses [DXCluster.info](https://www.dxcluster.info/telnet/status.php) and [DXLab](https://www.dxlabsuite.com/dxlabwiki/CollectingSpotsRBN). It is an offline list. Availability and each node's admission policy may change. Add or remove your own entries on the radio. The directory and feed views follow the workflow in the [Log4OM Quick Start Guide](https://www.log4om.com/l4ong/usermanual/Quick_Start_Guide.pdf#page=13).

[Nodes](results/app-r40/connection.png) · [Touch keyboard](results/app-r40/keyboard.png) · [Spot list](results/app-r40/spots.png) · [Update from USB](results/app-r40/update.png) · [Uninstall](results/app-r40/uninstall.png)

## Recent spots and the raw feed

**Recent spots on login** defaults to on. A successful session requests `SH/DX` once. The server chooses how many stored reports it returns. The [CC User manual](https://www.g4ifb.com/CC_User_Manual.pdf#page=75) and [DXSpider command reference](https://www.dxcluster.org/usermanual_en-12.html) describe this command. The client accepts conventional dated history rows, keeps the reported UTC time and drops expired spots. The same age, source, mode and location rules apply to live and recent reports.

**Raw feed** displays the last 300 text lines before filtering, including banners, server responses and any unsupported reports. Telnet negotiation bytes, terminal styling and nonprinting characters are removed. Lines beginning with `>` identify client requests. **Pause** freezes the view while the connection continues. **Older**, **Newer** and **Resume** navigate the feed. **Clear** empties the text view. **Recent spots** requests history again. Switching connections starts a new buffer. No raw log is saved to disk.

[Raw feed](results/app-r40/raw.png) · [Receiving location](results/app-r40/location.png)

## Receiving location

**Location** filters the station that heard the DX. The **ST** column shows the spotter’s state or province. **DX country** belongs to the station being reported.

Open [Countries](results/app-r40/countries.png) or [States or provinces](results/app-r40/states.png). Search by name or code and tap rows to select or deselect them. Search keeps selections from other pages. **Select All** and **Clear All** affect the whole list. **Done** updates the draft and **Back** cancels the picker. An empty list leaves that group unrestricted. Selecting every region still requires a reported region.

| Field | Example | Effect |
|---|---|---|
| Countries | United States, Canada, Japan | Accept spotters from any selected country |
| States or provinces | California, Nevada, Arizona, British Columbia | Accept any selected region, excluding reports with no region |
| Both | United States and California, Nevada | Accept only California and Nevada spotters |
| Both empty | **Clear both** | Remove the country and region restrictions |

Tap **Save settings** to apply. A radius under **Filters** further restricts the result. US includes Alaska and Hawaii. Country comes from the spotter callsign and the local prefix table. A state or province requires data supplied by the feed. The plugin does not infer a state from a US callsign number. On compatible nodes, enable **Request extended spots** to send `SET/VE7CC` on connection. This optional format can carry separate DX and spotter state and grid fields, as described in the [CC User manual](https://www.g4ifb.com/CC_User_Manual.pdf#page=8). Support depends on the node. The command defaults to off.

The newest qualifying report wins for each callsign on each band. For example, an out-of-area report at the same frequency leaves an earlier local match visible until it expires. Up to ten distinct recent reporting calls are tracked per spot. The minimum spotters setting counts qualifying reports only.

## On the air

Tap a callsign to tune its receiver. [Hold your finger on the callsign](results/app-r40/touch-hold.png) for about half a second or right-click to open details. Releasing after a hold leaves the frequency alone. Disable **Tap a label to tune** to make a short tap open details too. Presses outside labels, including on the line itself, continue to KUI. A drag starting on a label cancels selection. Reports that have moved or expired cannot be tuned from stale details.

Select a row on **Spots** to see the reporting station, country, UTC time, mode, comment and number of distinct reporting calls. Choose **Tune MAIN A** or **Tune SUB B**. Normal tuning leaves mode, bandwidth and split unchanged. If a comment gives a numeric UP, DN or DOWN offset, review the proposed B frequency. **Confirm split** tunes A to the spot, B to the displayed offset and enables split. Back cancels. This affects the radio's transmit frequency for future transmissions. There is no command to key the transmitter or change TEST mode. The controls submit requests to KUI. Verify actual dial and split state on the K4.

[Dual display](results/app-r40/dual.png) · [Fn open](results/app-r40/fn-open.png) · [Details](results/app-r40/details.png) · [Split confirmation](results/app-r40/confirm.png)

## Which spots appear

- The client accepts conventional DX de reports in kHz. It keeps the newest report for each callsign on each band. A move over 1 kHz resets the confirming spotters. A repeated report from one spotter refreshes the age without adding another confirmation. A UTC stamp is used when supplied, with receipt time as the fallback.
- Reports from all bands share one RAM cache. The limits are 5,000 spots overall and 1,000 per band. The first records evicted are the oldest. Reports expire after 30 minutes by default, adjustable from 5 to 120 minutes. Cleanup runs every 15 seconds. No spot history or raw network log is written to the radio.
- Each pane uses its own center, span, width, height and waterfall percentage. Horizontal callsigns have a dark outline. A thin gray line marks the reported frequency below each label and stops above the waterfall. Lines skip other labels, and calls at the same frequency share a line. Recent spots are bright and fade toward half brightness. Newest spots are placed first. Older calls stack or drop out when they would overlap or clip. The maximum is 25 in single mode and 12 per dual pane. At 50% waterfall a 132-pixel pane fits up to ten single or eight dual labels.
- **Filters** includes human and skimmer reports, modes, domestic DX, minimum spotters, radius and worked stations. Mode and source come from the report text and spotter suffix. Untagged modes use Other. FT8 and FT4 default to off. The selected node determines which reports it sends.
- Enter a Maidenhead grid and a radius in kilometers for geographic filtering. Zero disables the radius. A trailing locator after the UTC stamp is interpreted as the spotter's grid. **Allow country estimates** permits an approximate country center when the grid is missing. Prefix-based country estimates can be inaccurate for portable calls and large countries.
- **Lists & log** accepts exact calls separated by spaces or commas. Ignore takes precedence. The symbols are **\*** for a watched call, **~** for a worked call, and **+** for a country absent from a loaded log. They remain legible in grayscale. Worked status compares calls across all bands. Country hints use the shared local CTY prefix data and do not certify award credit.

[Filters](results/app-r40/filters.png) · [Lists and log](results/app-r40/lists.png)

## ADIF

Choose **Load ADIF from USB** and select an .adi or .adif file in the drive root. Up to 8 MiB and 100,000 unique calls are supported. Only a session's call and country sets are retained in RAM. A failed import keeps the previous log. **Clear log** releases the imported status.

The included reader mounts a single FAT32 volume in the front USB port read-only while loading the log. Remove the drive when the import finishes. Load the log again after restarting the radio.
