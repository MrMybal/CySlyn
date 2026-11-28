---
id: events
title: Événements bruts et entrées
description: Lire les entrées brutes et respecter la durée de vie des textes.
section: Manuel
order: 30
parent: overview
sourceRevision: 1
---

## File et durée de vie {#queue}

Allouez `EventQueue` une fois, puis appelez `clear()` et `pollEvents(queue)` ou `waitEvents(queue, timeoutMs)`.
La collecte ajoute les événements sans vider la file. `OsEvent` est un enregistrement de 64 octets à copie triviale.
Les références de texte pointent dans l'arène : lisez-les via `queue.text(ref)` et copiez-les avant le prochain vidage.

Valeurs par défaut : 4096 événements et 64 Kio de texte UTF-8. Un `push()` direct compte les pertes si la file
est pleine ; le texte est tronqué aux frontières UTF-8 si son stockage est épuisé. `droppedEvents()` et
`truncatedTexts()` persistent après vidage. La pompe diffère les événements restants lorsque la capacité en
événements est épuisée. Dimensionnez également le stockage texte selon votre charge.

Une demande de fermeture ne détruit pas la fenêtre. Traitez `WindowCloseRequested`, libérez les ressources
applicatives, puis appelez `destroyWindow`. `QuitRequested` signale l'arrêt de l'application.

## Clavier et texte {#keyboard}

Utilisez `KeyPayload::scancode` pour les associations physiques (valeurs USB HID alignées sur SDL3/CyPylor),
`keycode` pour les raccourcis dépendant de la disposition et `localizedKeyName` pour les libellés.
La position physique `Scancode::W` est libellée « Z » sur un AZERTY français. Actualisez-les sur `KeymapChanged`.

Appelez `startTextInput(window)` pendant l'édition. `TextInput` contient l'UTF-8 validé ; `TextEditing` décrit
la composition IME et sa sélection. Positionnez les candidats avec `setTextInputArea`, puis appelez
`stopTextInput` à la fin. Ne déduisez pas le texte saisi des événements de touche.

## Pointeur et tactile {#pointer}

`LockedRelative` masque/verrouille le curseur et fournit par défaut les deltas bruts non accélérés `motion.dx/dy` ;
`relativeMouseSystemScale=true` active l'échelle système. `Confined` restreint un rectangle logique.
`Normal` et `Hidden` gèrent la visibilité habituelle. Les pilotes restreints peuvent retourner `NotSupported`.

Le tactile utilise des coordonnées normalisées entre 0 et 1. Pincement, connexion clavier/souris et glisser-déposer
ont leurs événements propres. Le stylet est écarté après la synthèse souris/tactile SDL. Actions, combos,
zones mortes et sémantique des manettes relèvent du consommateur. Voir [le partage SDL3](doc:integration#sdl3).
