---
id: os-services
title: Services OS et cycle de vie
description: Utiliser dialogues natifs, presse-papiers, alimentation et cycle de vie mobile.
section: Manuel
order: 60
parent: overview
sourceRevision: 2
---

## Dialogues fichiers natifs {#dialogs}

Incluez `cyslyn/os/FileDialog.h`. Renseignez un `FileDialogDesc` avec type (`OpenFile`, `SaveFile` ou
`OpenFolder`), parent facultatif, titre, emplacement initial et filtres tels que `{"Images", "png;jpg"}`.
Vérifiez `showFileDialog(system, desc)` pour obtenir l'identifiant de requête, puis continuez à collecter les événements.

`FileDialogResult` fournit identifiant, statut et nombre de chemins, suivi d'autant d'événements `FileDialogPath`.
Lisez les chemins via `queue.text(event.dialog.path)` et copiez-les avant vidage. Attendez `count` chemins : une grande
sélection arrive en plusieurs collectes. La réponse met fin à un `waitEvents()` en cours.
L'annulation est un résultat normal. Les dialogues natifs peuvent apparaître même avec le pilote vidéo offscreen de SDL.

## Presse-papiers, dépôt et alimentation {#desktop}

Les fonctions libres de `cyslyn/os/Clipboard.h` écrivent/lisent du texte UTF-8 ; la sélection primaire dépend
du support X11/Wayland. Le dépôt émet `DropBegin`, des positions, `DropFile`/`DropText` et `DropComplete`.
Leurs textes utilisent l'arène de la file.

`powerInfo()` fournit source, charge et durée restante si disponibles. `setKeepScreenAwake` contrôle
l'inhibition de veille d'écran (active par défaut) ; `systemTheme()` et `SystemThemeChanged` suivent les
préférences de thème. Les fonctions natives indisponibles retournent `NotSupported`.

## Cycle de vie mobile et callbacks immédiats {#lifecycle}

Définissez `WindowSystemDesc::immediateCallback` pour les événements ne pouvant attendre le prochain poll,
comme le passage en arrière-plan Android, l'arrêt, la mémoire faible et le rendu pendant un redimensionnement.
Le callback s'exécute dans la pompe/surveillance OS et peut employer un autre thread sur certaines plateformes :
gardez-le court et respectez la propriété des ressources et threads.

Windows et macOS empêchent `pollEvents()` de revenir tant que l'utilisateur déplace ou redimensionne une fenêtre. Sans
callback, l'image reste figée pendant ce temps. Dessinez une image quand le callback reçoit `WindowExposed` ;
`examples/LiveResize.cpp` est un programme complet à recopier. CySlyn compilé sans `NDEBUG` écrit un avertissement dans
le journal SDL quand une fenêtre se fige ainsi. La variable d'environnement `CYSLYN_DEV_WARNINGS` à `1` ou `0` le force
ou le masque dans toute compilation.

Sous Android, libérez la présentation sur `AppWillEnterBackground` et recréez-la après `AppDidEnterForeground`.
Le moteur fournit les classes Java SDLActivity et un `libmain.so` exportant `SDL_main`.
Le script de compilation natif seul ne produit pas d'APK et ne démontre pas la compatibilité sur appareil.
