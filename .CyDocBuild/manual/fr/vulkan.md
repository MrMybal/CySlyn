---
id: vulkan
title: Surfaces Vulkan
description: Créer les surfaces de présentation et gérer les swapchains.
section: Manuel
order: 50
parent: integration
sourceRevision: 1
---

## Créer une surface {#surface}

Liez `CySlyn::VulkanSurface` et incluez `cyslyn/gpu/VulkanSurface.h`.
Créez la fenêtre avec `WindowDesc::surfaceApi = SurfaceApi::Vulkan` ; une fenêtre ordinaire ne peut pas obtenir cette capacité ensuite.

1. Vérifiez `requiredVulkanInstanceExtensions(system)`.
2. Obtenez `vulkanGetInstanceProcAddr(system)` et vérifiez qu'il n'est pas nul avant de le transmettre au loader Vulkan.
3. Créez votre `VkInstance` avec ces extensions d'instance.
4. Appelez `createVulkanSurface(system, window, instance)` et vérifiez son `Result`.
5. Sélectionnez la file de présentation et créez la swapchain dans le moteur de rendu.

Les headers publics CySlyn ne nécessitent pas de headers Vulkan. Les handles dispatchables transitent en `void*` ;
les surfaces en `std::uint64_t`. Reconvertissez-les dans le moteur de rendu. `vulkanPresentationSupport`
interroge une famille de files avant création de surface ; `vulkanDrawableSize` retourne les pixels du framebuffer.

Les chaînes d'extensions restent valides tant que la bibliothèque Vulkan est chargée. Les fenêtres Vulkan la
chargent implicitement ; `loadVulkanLibrary` accepte aussi un chemin facultatif. Gardez-la chargée pendant
l'utilisation des fonctions/ressources dépendantes.

## Durée de vie pilotée par les événements {#lifecycle}

| Événement / action | Action du moteur de rendu |
| --- | --- |
| `WindowPixelSizeChanged` | Recréer la swapchain en pixels |
| Minimisation / étendue nulle | Suspendre la présentation |
| Changement HDR / moniteur | Réévaluer format de surface et espace colorimétrique |
| `WindowExposed` immédiat pendant le redimensionnement, `windowData.x == 1` | Redessiner si nécessaire |
| Android `AppWillEnterBackground` | Détruire immédiatement swapchain et surface |
| Android `AppDidEnterForeground` | Recréer surface et swapchain |
| Destruction | Détruire swapchain, surface, puis fenêtre/instance |

Utilisez `destroyVulkanSurface` avec l'instance et les callbacks d'allocation correspondants.
CySlyn ne possède pas vos ressources de rendu. `examples/VulkanSurfaceBootstrap.cpp` illustre la boucle complète.

## Erreurs {#errors}

Null n'a pas de surface Vulkan native. SDL offscreen exige une extension headless adaptée.
La présentation indisponible retourne `NotSupported` ; une fenêtre non Vulkan retourne `InvalidState` ;
une instance nulle retourne `InvalidArgument`. Conservez les messages du pilote pour les autres erreurs.
