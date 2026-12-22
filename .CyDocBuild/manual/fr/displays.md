---
id: displays
title: Fenêtres, DPI et HDR
description: Choisir les modes plein écran et interpréter les dimensions et le HDR.
section: Manuel
order: 40
parent: overview
sourceRevision: 2
---

## Modes de fenêtre {#modes}

| Mode | Comportement |
| --- | --- |
| `Windowed` | Fenêtre ordinaire, éventuellement sans bordure ou avec chrome personnalisé |
| `BorderlessFullscreen` | Couvre le moniteur sans changer son mode vidéo |
| `ExclusiveFullscreen` | Demande une résolution et une fréquence prises en charge par le moniteur |

Énumérez `displayModes(monitor)` ou utilisez `closestDisplayMode` pour le moniteur hébergeant la fenêtre.
Transmettez le mode choisi à `setWindowMode(window, WindowMode::ExclusiveFullscreen, &mode)`.
Les demandes non prises en charge retournent `NotSupported` ; quitter l'exclusif restaure le mode du bureau.

`refreshRateMilliHz` représente la fréquence rationnelle × 1000 (59940 signifie 59,94 Hz).
Les changements peuvent être asynchrones sous X11, Wayland et macOS : observez `WindowEnterFullscreen`,
`WindowLeaveFullscreen` et les événements de taille. Un compositeur peut refuser une demande.

## Taille logique et framebuffer {#dpi}

Utilisez `logicalSize` pour l'interface et `framebufferSize` pour les cibles de rendu et l'étendue de swapchain.
`pixelDensity` relie pixels et unités logiques ; `displayScale` fournit l'échelle d'interface OS.
Le drapeau `HighPixelDensity`, actif par défaut, demande un framebuffer pleine résolution.

Écoutez `WindowResized`, `WindowPixelSizeChanged`, `WindowDisplayScaleChanged` et `WindowMonitorChanged`.
Actualisez les informations du moniteur après connexion ou changement de mode.
Le chrome personnalisé emploie `CustomChromeDesc` ou `setHitTestCallback` pour les zones de titre/redimensionnement
et les zones réservées aux contrôles clients.

## Interprétation HDR {#hdr}

| Champ | Signification |
| --- | --- |
| `hdrEnabled` | L'OS compose actuellement cette sortie en HDR |
| `sdrWhiteLevel` | Blanc SDR linéaire ; multiplier par 80 pour les nits |
| `hdrHeadroom` | Plage disponible au-dessus du blanc SDR |
| `maxLuminanceNits` et champs associés | Métadonnées de dalle Windows DXGI ; 0 signifie inconnu |
| `peakNits()` | Blanc SDR si HDR désactivé ; sinon pic connu ou blanc × headroom |

SDL3 fournit blanc/headroom par fenêtre. Consultez l'état de la fenêtre cible et `WindowHdrStateChanged`.
`MonitorHdrChanged` arrive juste avant eux, une fois par changement du moniteur, et `monitorInfo()` donne la même réponse.
SDL3 ne dit rien d'un moniteur qui n'a aucune de vos fenêtres : le changement est alors signalé quand une fenêtre y est
créée. D'ici là, ses informations peuvent être des valeurs par défaut ; sous Windows, `hdrEnabled` est toujours à jour.
Le moteur de rendu choisit formats, espace colorimétrique et tone mapping avec ces valeurs ; voir [Vulkan](doc:vulkan#lifecycle).
