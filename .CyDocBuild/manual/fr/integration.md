---
id: integration
title: CMake et responsabilités
description: Choisir les cibles CMake, partager SDL3 et définir la propriété des ressources.
section: Manuel
order: 20
parent: overview
sourceRevision: 1
---

## Cibles exportées {#targets}

```cmake
find_package(CySlyn 0.1 CONFIG REQUIRED COMPONENTS Core VulkanSurface)
target_link_libraries(app PRIVATE CySlyn::CySlyn CySlyn::VulkanSurface)
```

| Cible | Rôle |
| --- | --- |
| `CySlyn::CySlyn` | Interface principale, lie Core |
| `CySlyn::Core` | Fenêtres, moniteurs, événements et services OS |
| `CySlyn::VulkanSurface` | Pont de présentation facultatif |

Un projet parent peut utiliser `add_subdirectory(CySlyn)`. `CYSLYN_BUILD_VULKAN_SURFACE` contrôle la cible Vulkan ;
`CYSLYN_BUILD_TESTS` et `CYSLYN_BUILD_EXAMPLES` activent les cibles de développement.
`CYSLYN_WITH_SDL3=OFF` crée une bibliothèque Null seule.

## SDL3 local et partage {#sdl3}

Ordre de résolution : cible `SDL3::SDL3-static` existante, variable cache/environnement `CYSLYN_SDL3_SOURCE_DIR`,
`third_party/sdl3/`, `../third_party/SDL3`, puis `find_package(SDL3)`. Aucun téléchargement n'a lieu pendant la compilation.
Le paquet installé résout l'archive statique SDL3 tout en gardant ses headers privés.

Utilisez une seule cible SDL3 statique avec CyPylor. CySlyn détient des références vidéo/événements ; les autres
clients SDL devraient utiliser `SDL_InitSubSystem` / `SDL_QuitSubSystem` et éviter `SDL_Quit` global. Collectez
CySlyn en premier : les événements tiers manette/joystick, capteur, audio, caméra, rendu et utilisateur restent disponibles dans l'ordre.

## Propriété des ressources {#ownership}

Créez et manipulez un `WindowSystem` sur un seul thread, le principal sur les plateformes Apple. Seul `wakeUp()`
est thread-safe. SDL3 autorise un système actif par processus ; plusieurs systèmes Null indépendants peuvent coexister.

Le système possède fenêtres et curseurs. L'application possède périphérique de rendu, instance Vulkan, surfaces
et swapchains. Détruisez swapchains/surfaces avant leur fenêtre et instance. Copiez les textes avant de vider la file.

L'installation CMake inclut le manuel complet dans `share/CySlyn/Documentation` si le lecteur généré existe et
`CYSLYN_INSTALL_DOCUMENTATION=ON`. La lecture ne nécessite pas Node.js.
