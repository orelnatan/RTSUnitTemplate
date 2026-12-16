# Plugin Module — RTS Unit Template C++ Reference

*C++ Reference · Chapter 33 of 39 Plugin Module*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/plugin-module

## FRTSUnitTemplateModule

1. **Purpose**: Acts as the module entry point, orchestrating the lifecycle and bootstrapping the Mass Entity replication system for every world instance.
2. **Implementation (CPP Analysis)**:
   * `StartupModule()`: Subscribes to three critical engine delegates: `FWorldDelegates::OnPreWorldInitialization`, `FWorldDelegates::OnPostWorldInitialization`, and `FCoreUObjectDelegates::PostLoadMapWithWorld`. Each callback executes a lambda that triggers `RTSReplicationBootstrap::RegisterForWorld(*World)`. This multi-layered approach ensures the Mass replication bubble info class is registered regardless of the world's creation context (e.g., initial load, seamless travel, or browsing).
   * `ShutdownModule()`: Manages resource cleanup by unregistering the stored `FDelegateHandle` members (`PreWorldInitHandle`, `WorldInitHandle`, `PostLoadMapHandle`) from their respective delegates and resetting them to prevent dangling references during module unloading.
3. **Blueprint Interface**: None. This is a native C++ module implementation of `IModuleInterface` and does not inherit from `UObject` or `AActor`.
4. **Component Architecture**: Not applicable. The class serves as a singleton-like manager for module initialization and does not participate in the Actor-Component framework.
5. **Network/Replication**: Provides the infrastructure bootstrap for the entire module's replication layer. While the module class itself is not replicated, it is responsible for ensuring that `RTSReplicationBootstrap` activates the Mass replication framework for networked game worlds.

---
