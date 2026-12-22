---
id: troubleshooting
title: Dépannage et limites
description: Diagnostiquer les limites des backends, événements et plateformes.
section: Manuel
order: 90
parent: overview
sourceRevision: 2
---

## Backend indisponible {#backend}

Si la création retourne `BackendUnavailable`, lisez son message. Vérifiez que SDL3 est compilé, que le pilote
vidéo demandé existe et qu'une session d'affichage est accessible. Utilisez `BackendKind::Null` sans écran.
Une demande SDL3 explicite ne peut pas réussir avec une compilation Null seule.
Un second système SDL3 actif retourne `InvalidState` : partagez l'existant ou détruisez-le d'abord.

## Demandes ignorées ou non prises en charge {#requests}

Vérifiez chaque statut. Sous Wayland, positionnement, opacité, icônes et IME dépendent des protocoles du
compositeur ; le plein écran peut être asynchrone ou refusé. Observez événements/état plutôt que de supposer
qu'une demande acceptée est déjà visible. Offscreen limite modes vidéo, hit-test et icônes.
Pour Vulkan indisponible, examinez [les erreurs de surface](doc:vulkan#errors).

Si le texte manque ou devient invalide après une image, copiez-le avant `EventQueue::clear()`.
Si `droppedEvents()` augmente, un `push()` direct n'avait plus de place : agrandissez la capacité. Si `truncatedTexts()`
augmente, un texte dépassait l'arène. Si les événements n'arrivent plus, videz la file avant chaque collecte.
Si l'image se fige quand une fenêtre est déplacée ou redimensionnée, [dessinez depuis le callback immédiat](doc:os-services#lifecycle).
Si le rendu est étiré ou tronqué, utilisez les pixels du framebuffer plutôt que les dimensions logiques d'interface.

## Périmètre des plateformes {#platforms}

| Cible / fonction | Limite |
| --- | --- |
| Windows / Linux | Le comportement natif dépend toujours du pilote/compositeur installé |
| Android arm64 | Couverture compilation/édition de liens seule ; aucune exécution sur appareil/émulateur établie |
| macOS / iOS | Non compilés et non exécutés pour cette publication |
| Nits physiques de la dalle HDR | DXGI sous Windows ; ailleurs 0 signifie inconnu |
| Blanc/headroom du moniteur | Données par fenêtre ; valeurs par défaut possibles sans fenêtre sur le moniteur |
| Stylet | Événements directs écartés ; synthèse souris/tactile SDL conservée |
| Dialogues fichiers | Natifs et asynchrones ; continuer la collecte et gérer l'annulation |

Aucun statut Alpha, Beta ou Stable n'a été établi pour la version 0.1.1.
Signalez les problèmes reproductibles dans le [suivi](https://github.com/MrMybal/CySlyn/issues), avec le nom du
backend, le message du statut et un exemple minimal. Employez des données fictives et omettez chemins privés et identifiants.
