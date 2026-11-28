---
id: headless
title: Simulation headless
description: Simuler moniteurs, fenêtres et entrées sans écran.
section: Manuel
order: 70
parent: overview
sourceRevision: 1
---

## Choisir Null {#simulation}

Null est toujours disponible sans écran ni installation SDL3. Choisissez-le explicitement :

```cpp
cyslyn::WindowSystemDesc desc;
desc.backend = cyslyn::BackendKind::Null;
auto created = cyslyn::WindowSystem::create(desc);
if (!created) return 1;
auto ws = std::move(created).value();
auto* simulation = ws->headless();
```

Incluez `cyslyn/CySlyn.h` et `<utility>`. Vous pouvez aussi définir `CYSLYN_BACKEND=null` avec la sélection
automatique du backend. `headless()` retourne un pointeur nul sur les autres backends.

## Simuler des tâches {#controls}

Le bureau par défaut contient un moniteur SDR 1920×1080 à 60 Hz. Ajoutez/supprimez/actualisez les moniteurs
et leurs modes, simulez redimensionnement, densité de pixels, déplacement, focus, minimisation, zone sûre ou fermeture.
Ces opérations actualisent l'état et mettent en file les mêmes types d'événements que le code applicatif consomme.

L'injection de touches, texte, souris et tactile exerce le chemin des événements bruts.
`setKeyboardLayout` choisit une simulation Qwerty/Azerty/Qwertz et émet `KeymapChanged`.
Les réponses de dialogue préprogrammées et contrôles presse-papiers/alimentation/thème rendent les services OS déterministes.

Vérifiez chaque statut retourné, collectez la file et examinez état/événements produits. Videz les anciens
événements avant chaque scénario et copiez les textes avant le prochain vidage. Plusieurs systèmes Null peuvent coexister.

## Périmètre {#scope}

Null simule le comportement applicatif ; il ne crée pas de surface native de présentation et ne démontre pas
le comportement d'un pilote, compositeur, écran HDR ou appareil natif. Les appels de surface Vulkan retournent
`NotSupported`. Passez à SDL3 sur la plateforme cible pour l'intégration native.
