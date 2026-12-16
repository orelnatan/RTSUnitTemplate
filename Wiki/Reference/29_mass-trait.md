# Mass Trait — RTS Unit Template C++ Reference

*C++ Reference · Chapter 29 of 39 Mass Trait*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/mass-trait

## UMassActorLinkTrait

1. **Purpose**: Core responsibility is to facilitate the connection between Mass Entities and the Unreal Actor system by ensuring the required actor-related fragments are present on the entity template.
2. **Implementation (CPP Analysis)**:
   * The class overrides `BuildTemplate(FMassEntityTemplateBuildContext& BuildContext, const UWorld& World)`.
   * It utilizes `BuildContext.AddFragment<FMassActorFragment>()` to inject the `FMassActorFragment` into the entity's definition.
   * This fragment is a prerequisite for the `UMassActorSubsystem` to track and manage the lifecycle of an Actor associated with a specific Mass Entity.
3. **Blueprint Interface**: As a `UMassEntityTraitBase` derivative, it is exposed to the MassConfig asset editor, allowing designers to add Actor Linking capabilities to entity templates via the UI.
4. **Component Architecture**: Inherits from `UMassEntityTraitBase`. It does not define custom components but acts as a configuration bridge to add data fragments to the ECS-style Mass architecture.
5. **Network/Replication**: The trait itself is a configuration object and does not replicate. The `FMassActorFragment` added by this trait follows standard Mass Fragment replication rules if configured in the Mass Entity's networking settings; however, actor-entity linking typically relies on the Actor's own replication for visual representation.

---
