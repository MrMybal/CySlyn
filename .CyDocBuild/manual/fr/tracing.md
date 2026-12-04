---
id: tracing
title: Débogage avec CyInsightLib
description: Capturer les opérations CySlyn dans la session de suivi commune de l'application.
section: Manuel
order: 95
parent: integration
sourceRevision: 1
---

## Activer l'instrumentation {#build}

`CYSLYN_TRACE` vaut OFF par défaut. OFF n'exige ni sources, ni headers, ni runtime CyInsightLib : les macros
privées disparaissent et leurs arguments ne sont pas évalués. SDL3 reste résolu localement comme auparavant.

```sh
cmake --preset windows-x64-trace
cmake --build --preset windows-x64-trace
ctest --preset windows-x64-trace
```

Utilisez `portable-trace` avec Ninja sur les autres plateformes de bureau. Le script accepte aussi `--trace`
et `--cyinsightlib <dossier-source>`. Avec le suivi actif, la résolution essaie la cible parent
`CyInsightLib::CyInsightLib`, un paquet CyInsightLib installé en version exacte 0.1.1 (aucune compatibilité binaire
n'est promise entre versions), puis la révision GitHub
`bc844721f2c1be0d037cc506be4f7d0d921329a4`. Le dépôt privé utilise votre gestionnaire d'identifiants Git habituel ;
ne placez jamais d'identifiants dans l'URL ou les fichiers CMake. `FETCHCONTENT_SOURCE_DIR_CYINSIGHTLIB` fournit des sources locales.

La solution de repli compile un runtime partagé unique. Ses options sont limitées en portée pour préserver
les réglages de SDL3 et de l'hôte. Aucune instrumentation CySlyn n'est ajoutée à SDL3, Vulkan-Headers, CyDoc ou au runtime lui-même.

## L'application possède la session {#session}

Fournissez le runtime commun avant `add_subdirectory(CySlyn)` dans un projet parent et activez `CYSLYN_TRACE`.
L'application lie le même runtime et pilote `cyi::Session` ; CySlyn ne crée ni session, ni thread, ni fichier de trace.
Avec des DLL/plugins, tous les modules instrumentés doivent résoudre le même runtime partagé, avec compilateur,
architecture, runtime C++ et configuration Debug/Release compatibles.

```cpp
#include <CyInsightLib/CyInsight.hpp>

cyi::Session session;
cyi::Config config;
config.file = "capture.cytrace";
std::string error;
const bool tracing = session.Start(config, error);
// Executer l'application meme si le suivi n'a pas pu demarrer.
// Les limites d'images et noms de threads appartiennent a l'application.
// Fermer les portees et rejoindre les producteurs avant l'arret/dechargement.
session.Stop();
```

Appelez `Read()` depuis un overlay ou un chemin de contrôle, hors du travail mesuré. Un `config.file` vide
active uniquement la collecte directe. Avec `background_thread=false`, appelez explicitement `Pump()`.
Voir le [guide amont d'intégration des sessions](https://github.com/MrMybal/CyInsightLib/blob/main/docs/Integration.md).

## Capturer un exemple {#capture}

Le preset de suivi construit une petite application headless qui possède sa session et ses limites d'images :

```sh
build/windows-x64-trace/Release/cyslyn_example_TraceCapture.exe capture.cytrace
```

Pour un build portable, lancez `build/portable-trace/cyslyn_example_TraceCapture`. Le fichier contient les
événements natifs CyInsightLib et peut être relu par son lecteur de traces. Les exemples/tests Windows copient
la DLL du runtime près de l'exécutable. Les paquets instrumentés installés résolvent CyInsightLib via
`find_dependency` ; déployez le runtime compatible avec l'application. Les paquets ordinaires n'ont pas cette dépendance.

## Mesures disponibles {#measurements}

Les portées préfixées `CySlyn.` couvrent la durée de vie système/fenêtre, collecte et attente d'événements,
changements de plein écran, presse-papiers/dialogues, requêtes moniteur/HDR et opérations de surface Vulkan.
Les portées du backend SDL3 mesurent les appels CySlyn autour du backend natif ; elles n'instrumentent pas les
internes de SDL. Les portées Vulkan mesurent la gestion CPU des surfaces, pas le temps de rendu GPU.

`CySlyn.EventQueue.events` et `.textBytes` échantillonnent l'utilisation juste avant `clear()`.
`.dropped` et `.truncated` échantillonnent les compteurs cumulés de la file, remis à zéro uniquement par
`resetCounters()`. `CySlyn.EventQueue.full` et `.textTruncated` marquent la saturation. Plusieurs files
partagent les noms des métriques ; la capture n'ajoute pas d'identité par file. Texte saisi, titres de fenêtres,
contenu du presse-papiers et chemins sélectionnés ne sont pas enregistrés comme charges de trace.
