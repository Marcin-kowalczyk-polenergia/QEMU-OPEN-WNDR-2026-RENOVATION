# The Tor switch in 2014

In 2014, two people could use the same WNDR4500v2 and take different routes to the Internet. One could point a browser at the router’s proxy to use Tor while the other carried on browsing directly. I called that requirement *równoległość* on page 20 of my engineering thesis. The same choice still works in 2026.

**Marcin Kowalczyk**<br>
*Integracja systemu anonimizacji ruchu sieciowego TOR wraz z technologią dostępową do sieci .ONION na przełączniku warstwy trzeciej*<br>
Polsko-Japońska Wyższa Szkoła Technik Komputerowych (PJWSTK), Warsaw, February 2014.<br>
Thesis supervisor (*promotor*) — **dr inż. Tomasz Kaszuba**

[Read the original thesis in Polish (PDF)](PRACAVF.pdf) · [Open Figure 10 (WebP)](Flowchart.webp)

The title translates as *Integrating Tor traffic anonymization and access to .onion services on a Layer 3 switch*.

The thesis and diagram are historical documents outside the scope of the project’s MIT license. See pages 56–57 for the figure and listing credits.

## Where to start

| Pages | What to look for |
| --- | --- |
| 19–20 | The design goals, including why the proxy is optional |
| 22 | Figure 7 shows how the development machine, test machine and router were connected |
| 33 | Figure 8 shows the Tor switch on the original dashboard |
| 46–49 | Tests on the physical router, including the process list and Tor streams and circuits |
| 51–52 | An onion service in the browser and the small programs behind the switch |

## Reading Figure 10

Page 49 refers to Figure 10. In the original PDF, page 50 contains only the page number. Open the [separate diagram](Flowchart.webp) on a white background to see the labels on the arrows. *Tak* means yes and *nie* means no.

- **Top left** — After boot, Boa starts the CGI interface and waits for someone to use the switch.
- **Left column** — Turning Tor on loads any missing working files and starts the monitor, Tor and Polipo. Tor then builds its first circuits.
- **Right side** — Follow the blue arrows from *TOR w stanie gotowości* (Tor ready). The upper branch shows a request for an onion service. The middle branch checks for idle circuits and streams once an hour.
- **Bottom loop** — The six-hour timer restarts Tor while Polipo and the CGI server keep running. Turning the switch off follows a separate path that also stops the monitor and Polipo.

The diagram describes the physical router in 2014. The QEMU edition uses Privoxy and reports Tor’s own bootstrap progress. For current instructions, see [Use Tor in one application](../README.md#use-tor-in-one-application).
