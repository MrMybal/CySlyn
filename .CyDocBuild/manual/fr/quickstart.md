---
id: quickstart
title: Première fenêtre
description: Compiler la bibliothèque et créer une fenêtre en vérifiant les erreurs.
section: Manuel
order: 10
parent: overview
sourceRevision: 1
---

## Prérequis {#requirements}

Utilisez CMake 3.24+, un compilateur C++20 et Python 3 pour les scripts. Les presets Windows utilisent Visual
Studio 2022 ; les presets portables utilisent Ninja. Fournissez SDL3 localement via `CYSLYN_SDL3_SOURCE_DIR`,
des sources dans `third_party/sdl3/` ou un paquet SDL3 statique installé. CySlyn ne télécharge jamais SDL3 pendant sa compilation.

```sh
python scripts/build.py --install build/install
```

Ajoutez le préfixe d'installation à `CMAKE_PREFIX_PATH` dans l'application et liez [les cibles exportées](doc:integration#targets).
Pour compiler sans écran, choisissez `windows-x64-headless` sous Windows ou `portable-headless` ailleurs.

## Première fenêtre {#first-window}

Liez ce programme complet à `CySlyn::CySlyn`. Chaque appel susceptible d'échouer est vérifié avant l'accès à sa valeur.

```cpp
#include <cyslyn/CySlyn.h>
#include <cstdio>
#include <utility>

int main() {
    auto created = cyslyn::WindowSystem::create();
    if (!created) {
        std::fprintf(stderr, "%s\n", created.status().message());
        return 1;
    }
    auto ws = std::move(created).value();
    auto window = ws->createWindow({.title = "Bonjour CySlyn"});
    if (!window) {
        std::fprintf(stderr, "%s\n", window.status().message());
        return 1;
    }
    cyslyn::EventQueue queue;
    bool running = true;
    while (running) {
        queue.clear();
        auto status = ws->waitEvents(queue, 16);
        if (!status) {
            std::fprintf(stderr, "%s\n", status.message());
            return 1;
        }
        for (const auto& event : queue.events())
            if (event.type == cyslyn::OsEventType::QuitRequested)
                running = false;
    }
    return 0;
}
```

Une fenêtre doit apparaître. Fermer la dernière fenêtre produit `QuitRequested` par défaut et termine la boucle.
Le système possède les fenêtres et les détruit à sa fermeture. Avec plusieurs fenêtres, traitez
`WindowCloseRequested` et appelez `destroyWindow(event.window)` après le nettoyage applicatif.

## Poursuivre {#next}

Manipulez le système sur le même thread. Collectez les événements avant le rendu et utilisez les pixels du
framebuffer pour les cibles de rendu. Poursuivez avec [la durée de vie des événements](doc:events#queue) et
[les DPI](doc:displays#dpi). Si la création échoue, lisez le message du statut et consultez
[le dépannage du backend](doc:troubleshooting#backend).
