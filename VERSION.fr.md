# Historique des versions de CySlyn

[English](VERSION.md)

## Non publié

- Intégration facultative `CYSLYN_TRACE` avec un runtime CyInsightLib commun, portées privées fenêtres/événements/OS/Vulkan,
  métriques de saturation de file et exemple de capture piloté par l'hôte.
- Presets de suivi et résolution du paquet installé ; les builds désactivés ne nécessitent ni SDK ni runtime CyInsightLib.

## 0.1.0 (2026-11-28)

- Première bibliothèque statique C++20 autonome de fenêtrage, écrans, cycle de vie OS et surfaces GPU de Cyngine (MIT).
- API publique sans headers SDL3, OS ou Vulkan : `WindowSystem`, `WindowDesc`/`WindowState`, `MonitorInfo`,
  `HdrCapabilities`, `DisplayMode`, curseurs, `NativeWindowHandle`, `EventQueue`, `OsEvent` de 64 octets,
  247 scancodes USB HID alignés sur SDL3, presse-papiers, dialogues fichiers, alimentation et thème.
- Backends SDL3 3.4.2 statique privé et Null/Headless avec simulation et injection via `HeadlessControl`.
- Modes fenêtré, plein écran sans bordure et exclusif, multi-fenêtres et chrome personnalisé.
- Multi-moniteurs, fréquences exactes, High-DPI, blanc/headroom HDR et luminance DXGI sous Windows.
- Entrées OS brutes : clavier, noms localisés, UTF-8/IME, souris relative, tactile, pincement et glisser-déposer.
- Partage de SDL3 avec CyPylor : références de sous-systèmes et conservation ordonnée des événements tiers.
- `CySlyn::VulkanSurface` : loader, extensions d'instance, création/destruction des surfaces et support de présentation.
- Presets et exports CMake, scripts de compilation/validation/Android et génération des tables de scancodes.
- Manuel HTML anglais/français généré avec CyDoc 0.2.0 et distribué avec le paquet CMake.

## Disponibilité et limites

- Première publication des sources ; aucun statut Alpha, Beta ou Stable n'a été établi.
- Windows x64 et Linux x64 (X11, Wayland, offscreen) ont été exercés. Android arm64 est couvert en compilation
  et édition de liens uniquement. macOS/iOS n'ont pas été compilés pour cette publication.
- Les fonctions Wayland dépendent des protocoles du compositeur. Les changements de plein écran peuvent
  être asynchrones ; les luminances physiques de dalle ne sont exposées que sous Windows.
- Aucun inventaire de bogues ticket par ticket n'est fourni ici. Consulter les limites du
  [manuel](Documentation/Documentation.html#/fr/troubleshooting) et le
  [suivi des problèmes](https://github.com/MrMybal/CySlyn/issues).
