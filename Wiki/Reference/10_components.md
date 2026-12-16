# Components — RTS Unit Template C++ Reference

*C++ Reference · Chapter 10 of 39 Components*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/components

## UStoryTriggerComponent

1. **Purpose**: Acts as an interface between actors and the `UStoryTriggerQueueSubsystem`. Its primary responsibility is to fetch story metadata from a `UDataTable` and request the subsystem to enqueue a story event based on either a specific row ID or a randomized selection.
2. **Implementation (CPP Analysis)**:

   * **Trigger Logic**: `ShouldTrigger` evaluates a probability check using `FMath::FRandRange(0.f, 100.f)` against the provided `ChancePercent`.
   * **Data Mapping**: `BuildQueueItemFromRow` uses `DataTable->FindRow<FStoryWidgetTable>` to retrieve raw data. It manually maps fields such as `StoryWidgetClass`, `StoryText`, `StoryImage`, and audio/material assets into an `FStoryQueueItem` container.
   * **Randomization**: `BuildQueueItemFromRandomRow` utilizes `StoryDataTable->GetRowNames()` to build an index array and selects a random element via `FMath::RandRange`.
   * **Subsystem Integration**: The component retrieves the `UStoryTriggerQueueSubsystem` from the `UGameInstance`. It passes `this` as the `TriggeringSource` within the queue item, allowing the subsystem to track which actor/component initiated the story event.
   * **Execution Flow**: `TryTriggerRandom` or `TriggerSpecific` are the entry points. If the queueing is successful, it broadcasts `OnStoryTriggered`.
3. **Blueprint Interface**:

   * **Properties**:
     + `LowerVolume` (float): Intended for audio ducking control when the story triggers.
     + `StoryDataTable` (UDataTable\*): Reference to the table containing `FStoryWidgetTable` rows.
   * **Events**:
     + `OnStoryTriggered`: Broadcast when a story is successfully enqueued.
     + `OnStoryFinished`: Broadcast meant to be triggered when the story UI/event completes.
   * **Functions**:
     + `TryTriggerRandom(float ChancePercent)`: Exposed for logic-based narrative injections.
     + `TriggerSpecific(FName RowName)`: Exposed for scripted sequence triggers.
4. **Component Architecture**:

   * **Constructor**: Explicitly sets `PrimaryComponentTick.bCanEverTick = false` to minimize overhead, as the component is entirely event-driven.
   * **Dependencies**: Relies on `FStoryWidgetTable` and `FStoryQueueItem` (defined in `StoryTriggerActor.h`) and `UStoryTriggerQueueSubsystem`.
5. **Network/Replication**:

   * This component does not implement any networking or variable replication. It is designed to run locally, typically on the client that manages the UI and Game Instance. If synchronized story triggers are required, the calling logic (e.g., in an Actor) must handle the RPCs before calling the component's functions.

---
