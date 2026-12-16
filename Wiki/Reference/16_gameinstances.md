# GameInstances — RTS Unit Template C++ Reference

*C++ Reference · Chapter 16 of 39 GameInstances*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/gameinstances

## URTSGameInstance

1. **Purpose**: Acts as the high-level manager for persistent game state and global logic that must survive level transitions within the RTS Template. It serves as the primary entry point for global systems that do not belong to specific actors or levels.
2. **Implementation (CPP Analysis)**:
   * Inherits from `UGameInstance`.
   * Currently utilizes default Unreal Engine `UGameInstance` lifecycle methods.
   * The implementation file (`RTSGameInstance.cpp`) includes the header and provides a stub for future global logic, such as session management or global setting initialization.
3. **Blueprint Interface**:
   * Class is marked with `UCLASS()`, making it available for Blueprint subclassing.
   * No specific `UPROPERTY` or `UFUNCTION` members are currently exposed in the provided source.
4. **Component Architecture**:
   * Constructor follows standard Unreal `GENERATED_BODY()` patterns.
   * No sub-objects or components are initialized in the current implementation.
5. **Network/Replication**:
   * As a `UGameInstance`, this object is not replicated. Each client and the server have their own local instance.
   * Used for storing local player data or handling client-side transition logic that does not require network synchronization via the actor replication system.

---
