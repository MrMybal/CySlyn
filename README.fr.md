<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/fr/overview">Manuel HTML local</a><br>
      <a href="https://github.com/MrMybal/CySlyn">Dépôt</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"><strong>CySlyn</strong><br><sub>Fenêtres · Écrans · Événements OS</sub></td>
    <td width="300" align="right" valign="top">
      <p><sub>Licence de la bibliothèque</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.fr.md"><strong>0.1.0</strong></a><br><strong>Première publication des sources</strong></p>
      <p><sub>Windows · Linux · Android¹</sub></p>
    </td>
  </tr>
</table>

<h1 align="center">CySlyn</h1>

Fenêtrage, écrans/HDR, cycle de vie OS et surfaces GPU de **Cyngine**, fournis dans une bibliothèque statique
C++20 autonome pour les développeurs de moteurs, de moteurs de rendu et d'outils de bureau.

> **0.1.0 · Première publication des sources**
>
> Aucun statut Alpha, Beta ou Stable n'a été établi. Windows et Linux sont les cibles de bureau exercées.
> ¹Android arm64 est couvert uniquement en compilation/édition de liens ; macOS/iOS restent non vérifiés.
> Consulter les [notes de version et limites](VERSION.fr.md) et le
> [suivi des problèmes](https://github.com/MrMybal/CySlyn/issues).

## À propos de CySlyn

Créez des fenêtres, inspectez les modes vidéo et capacités HDR, recevez les événements OS bruts et fournissez
à votre moteur de rendu les extensions Vulkan et la surface nécessaires. La même API publique propose un
backend Null/Headless déterministe pour les outils, serveurs et simulations. SDL3 est un backend statique privé ;
les headers publics n'exposent aucun header SDL, OS ou Vulkan. Les actions d'entrée et la sémantique des
manettes relèvent de l'application consommatrice ou de CyPylor.

## Fonctionnalités

- **Fenêtres :** multi-fenêtres, modes fenêtré/plein écran sans bordure/exclusif, fréquences exactes, chrome personnalisé et hit-test natif.
- **Écrans :** multi-moniteurs, tailles logiques/framebuffer High-DPI, blanc/headroom HDR et luminance de dalle sous Windows.
- **Événements :** scancodes USB HID, noms de touches localisés, UTF-8/IME, souris relative brute, tactile, pincement et glisser-déposer.
- **Services OS :** presse-papiers, dialogues fichiers natifs asynchrones, alimentation, contrôle de veille, thème et cycle de vie mobile.
- **Pont Vulkan :** accès au loader, extensions d'instance, support de présentation et création de surfaces dans `CySlyn::VulkanSurface`.
- **Intégration :** exports CMake, résolution locale de SDL3, sous-systèmes SDL3 partagés et préservation des événements des autres clients.
- **Diagnostic :** portées et métriques de file CySlyn facultatives via CyInsightLib, collectées par la session de l'application hôte.

---

## Installation

Cette publication fournit le code source. Compilez la bibliothèque et installez un paquet CMake :

```sh
python scripts/build.py --install build/install
```

Liez-la à votre application en ajoutant le préfixe d'installation à `CMAKE_PREFIX_PATH` :

```cmake
find_package(CySlyn 0.1 CONFIG REQUIRED COMPONENTS Core VulkanSurface)
target_link_libraries(app PRIVATE CySlyn::CySlyn CySlyn::VulkanSurface)
```

Le [manuel HTML](Documentation/Documentation.html#/fr/quickstart) s'ouvre depuis le disque après clonage ou
téléchargement du dépôt. Conservez le dossier `Documentation/` complet. La vue des fichiers GitHub n'exécute pas le lecteur.

## Sources, compilation et bibliothèques nécessaires

Prérequis : CMake 3.24+, un compilateur C++20 et Python 3 pour les scripts. Les presets Windows utilisent
Visual Studio 2022 ; les presets portables utilisent Ninja. Fournissez des sources SDL3 locales ou un paquet
SDL3 statique installé ; la compilation de la bibliothèque ne le télécharge jamais. La version de référence
du backend est **SDL3 3.4.2**.

```sh
git clone https://github.com/MrMybal/CySlyn.git
cd CySlyn
```

Définissez `CYSLYN_SDL3_SOURCE_DIR` vers vos sources SDL3. Vous pouvez aussi les placer dans `third_party/sdl3/`
ou `../third_party/SDL3`, ou fournir `SDL3::SDL3-static` depuis un projet parent.

```sh
python scripts/build.py
python scripts/validate.py
python scripts/build_android.py
```

Android exige un NDK local. Vulkan-Headers est facultatif et sert uniquement aux tests/exemples Vulkan ;
la bibliothèque elle-même n'en a pas besoin. Une compilation headless sans dépendance est également disponible :

```sh
cmake --preset portable-headless
cmake --build --preset portable-headless
ctest --preset portable-headless
```

Sous Windows, utilisez `windows-x64-headless` dans ces trois commandes. Le manuel explique la gestion des
erreurs, la boucle d'événements, le [HDR](Documentation/Documentation.html#/fr/displays) et
l'[intégration Vulkan](Documentation/Documentation.html#/fr/vulkan).

Pour le suivi, utilisez `cmake --preset windows-x64-trace` (ou `portable-trace`), puis compilez et lancez
CTest avec le même preset. `CYSLYN_TRACE=ON` réutilise le runtime du parent ou un paquet installé, ou récupère
la révision privée figée de CyInsightLib via vos identifiants Git. OFF n'exige pas CyInsightLib et n'émet aucun
appel de trace. L'application possède la session ; voir [la capture](Documentation/Documentation.html#/fr/tracing).

---

## Licence

CySlyn utilise la [licence MIT](LICENSE), © 2026 MrMybal CyberAlien.
Conservez les notices tierces complètes lors de la redistribution des composants concernés.

| Bibliothèque · sources | Licence · texte | Utilisation / périmètre |
| --- | --- | --- |
| [SDL3 3.4.2](https://github.com/libsdl-org/SDL/tree/release-3.4.2) | [zlib](third_party/licenses/SDL3-zlib.txt) | Backend OS statique privé ; facultatif en compilation headless seule. |
| [CyInsightLib 0.1.0](https://github.com/MrMybal/CyInsightLib) | [MIT](third_party/licenses/CyInsightLib-MIT.txt) | Runtime de suivi commun facultatif, uniquement avec `CYSLYN_TRACE=ON`. |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) | [Apache-2.0 OU MIT](https://github.com/KhronosGroup/Vulkan-Headers/blob/main/LICENSE.md) | Headers facultatifs des tests et exemples ; absents de la bibliothèque. |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc/tree/v0.2.0) | [MIT](Documentation/DocData/licenses/CyDoc-MIT.txt) | Générateur de documentation et lecteur HTML embarqué ; distinct du runtime C++. |

## Références et liens

- [Manuel français local](Documentation/Documentation.html#/fr/overview) · [English manual](Documentation/Documentation.html#/en/overview)
- [Notes de version](VERSION.fr.md) · [Provenance des dépendances](third_party/manifest.json) · [Détails des licences](docs/Licensing.md)
- [Dépôt des sources](https://github.com/MrMybal/CySlyn) · [Suivi des problèmes](https://github.com/MrMybal/CySlyn/issues)
