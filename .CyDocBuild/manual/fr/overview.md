---
id: overview
title: CySlyn
description: Découvrir fenêtres, événements bruts et surfaces GPU.
section: Manuel
order: 0
sourceRevision: 2
---

## Rôle {#purpose}

CySlyn 0.1.0 est la couche C++20 autonome de fenêtrage, écrans/HDR, cycle de vie OS et surfaces GPU de Cyngine.
Un backend SDL3 privé dessert les plateformes natives ; Null fournit un bureau simulé déterministe.
Les headers publics contiennent les types standard C++ et des handles natifs/GPU opaques.

Le consommateur gère le rendu, les actions d'entrée et la boucle du jeu. Cyveyl peut utiliser le pont de surfaces
Vulkan ; CyPylor peut recevoir les événements bruts tout en partageant SDL3.

## Choisir une tâche {#start}

- [Compiler et créer une première fenêtre](doc:quickstart#first-window).
- [Choisir les cibles CMake et partager SDL3](doc:integration#targets).
- [Gérer fenêtres, DPI et HDR](doc:displays#modes).
- [Lire les événements clavier, souris et texte](doc:events#queue).
- [Créer une surface Vulkan](doc:vulkan#surface).
- [Utiliser les services OS et le cycle de vie mobile](doc:os-services#dialogs).
- [Simuler un bureau headless](doc:headless#simulation).
- [Trouver les API publiques et contrats d'erreur](doc:api#headers).
- [Capturer les opérations CySlyn avec CyInsightLib](doc:tracing#build).
- [Résoudre les problèmes courants](doc:troubleshooting#backend).

## Versions et plateformes {#versions}

| Composant | Version | Rôle / licence |
| --- | --- | --- |
| CySlyn | 0.1.0 | Bibliothèque statique C++, MIT |
| SDL3 | 3.4.2, backend de référence | Backend OS privé, zlib |
| CyDoc | 0.2.0 | Lecteur HTML, MIT |

Windows et Linux sont les cibles de bureau exercées. Android arm64 est couvert uniquement en compilation/édition
de liens. Les chemins macOS/iOS existent via SDL3 mais n'ont pas été compilés pour cette publication.
Consultez les [limites des plateformes](doc:troubleshooting#platforms) avant de choisir une cible.

Ouvrez `Documentation.html` avec le dossier `DocData/` complet. La recherche ou Ctrl+K retrouve tâches et symboles ;
le sélecteur de langue bascule entre anglais et français. La bibliothèque n'a pas d'éditeur graphique séparé.
