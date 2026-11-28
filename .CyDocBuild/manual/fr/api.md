---
id: api
title: API publique et erreurs
description: Retrouver les headers publics, signatures et contrats des résultats.
section: Manuel
order: 80
parent: overview
sourceRevision: 1
---

## Headers publics {#headers}

| Header sous `cyslyn/` | Principaux points d'entrée publics |
| --- | --- |
| `CySlyn.h` | Inclusion globale |
| `window/WindowSystem.h` | `WindowSystem::create`, moniteurs, fenêtres, méthodes curseur/entrée/système |
| `window/Window.h` | `WindowDesc`, `WindowState`, modes, chrome |
| `events/EventQueue.h` | `EventQueue`, `EventQueueDesc`, arène texte et compteurs |
| `events/OsEvent.h`, `events/Scancode.h` | Types/charges des événements et scancodes USB HID |
| `display/Monitor.h`, `display/Power.h` | Modes vidéo, HDR, alimentation et thème |
| `window/HeadlessControl.h` | Interface de simulation/injection |
| `os/Clipboard.h`, `os/FileDialog.h` | Fonctions presse-papiers et dialogues asynchrones |
| `gpu/VulkanSurface.h` | Loader, extensions, création/destruction de surface, support de présentation |
| `core/Status.h`, `core/Types.h`, `core/Version.h` | Résultat/statut, identifiants typés et version |

## Contrat des résultats {#errors}

Les opérations susceptibles d'échouer retournent `Status` ou `Result<T>`. Vérifiez `isOk()` ou la conversion
booléenne explicite avant `value()`, déréférencement ou accès fléché ; accéder à la valeur d'un résultat en
erreur viole le contrat. `status().message()` explique l'échec. Copiez les messages à conserver : leur stockage
par le backend peut changer au prochain appel en échec sur le même thread.

| Code | Signification |
| --- | --- |
| `InvalidArgument` | Entrée invalide |
| `NotSupported` | Fonction indisponible sur ce backend/pilote |
| `NotFound` | Fenêtre, moniteur ou curseur inconnu |
| `BackendUnavailable` | Backend absent ou échec d'initialisation |
| `OutOfMemory` | Échec d'allocation |
| `PlatformError` | Échec natif ; examiner le message |
| `InvalidState` | État/cycle de vie invalide, par exemple second système SDL3 |
| `Cancelled` | Opération annulée |
| `QueueFull` | Capacité épuisée |

## Signatures principales {#signatures}

```cpp
static Result<std::unique_ptr<WindowSystem>> create(const WindowSystemDesc& desc = {});
Result<WindowId> createWindow(const WindowDesc& desc);
Status destroyWindow(WindowId window);
Status pollEvents(EventQueue& queue);
Status waitEvents(EventQueue& queue, std::uint32_t timeoutMs);
void wakeUp() noexcept;
Result<WindowState> windowState(WindowId window) const;
```

Ces membres appartiennent à `cyslyn::WindowSystem` ; les headers font autorité.
Conservez les identifiants dans leur système propriétaire, respectez [les threads](doc:integration#ownership)
et consultez [les guides pratiques](doc:overview#start) pour les paramètres et durées de vie.
