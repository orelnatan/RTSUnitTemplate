# NavAreas — RTS Unit Template C++ Reference

*C++ Reference · Chapter 31 of 39 NavAreas*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/navareas

## UNavArea\_EnergyWall

1. **Purpose**: Defines a specialized navigation area specifically for energy wall obstacles. Its primary responsibility is to mark regions of the NavMesh as impassable or extremely high-cost to prevent standard pathfinding from routing units through these structures.
2. **Implementation (CPP Analysis)**:
   * **Pathfinding Cost**: In the constructor, `DefaultCost` is initialized to `10000000.f`. While logic elsewhere (filters) might exclude this area entirely, the extremely high cost ensures it is avoided by the A\* algorithm as a fallback.
   * **Debug Visualization**: `DrawColor` is set to `FColor::Orange`. This facilitates visual verification of the NavMesh generation in the editor or during runtime using navigation debug commands.
3. **Blueprint Interface**:
   * **UCLASS**: Marked with `RTSUNITTEMPLATE_API`, making the class accessible to other modules. It is available in the Unreal Editor for assignment to Nav Modifier components.
4. **Component Architecture**:
   * **Inheritance**: Subclasses `UNavArea_Obstacle`, inheriting standard obstacle behavior.
   * **Constructor**: Utilizes `const FObjectInitializer& ObjectInitializer` to configure default object properties during the engine's class default object (CDO) creation.
5. **Network/Replication**: As a `UNavArea` derivative, this class does not contain per-instance state that requires replication. Navigation data is primarily utilized by the server-side navigation system for pathfinding; clients may use it for local movement prediction if configured.

---
