---
id: os-services
title: Services OS et cycle de vie
description: Utiliser dialogues natifs, presse-papiers, alimentation et cycle de vie mobile.
section: Manuel
order: 60
parent: overview
sourceRevision: 1
---

## Dialogues fichiers natifs {#dialogs}

Incluez `cyslyn/os/FileDialog.h`. Renseignez un `FileDialogDesc` avec type (`OpenFile`, `SaveFile` ou
`OpenFolder`), parent facultatif, titre, emplacement initial et filtres tels que `{"Images", "png;jpg"}`.
Vérifiez `showFileDialog(system, desc)` pour obtenir l'identifiant de requête, puis continuez à collecter les événements.

`FileDialogResult` fournit identifiant, statut et nombre de chemins, suivi d'autant d'événements `FileDialogPath`.
Lisez les chemins via `queue.text(event.dialog.path)` et copiez-les avant vidage.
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

Sous Android, libérez la présentation sur `AppWillEnterBackground` et recréez-la après `AppDidEnterForeground`.
Le moteur fournit les classes Java SDLActivity et un `libmain.so` exportant `SDL_main`.
Le script de compilation natif seul ne produit pas d'APK et ne démontre pas la compatibilité sur appareil.
