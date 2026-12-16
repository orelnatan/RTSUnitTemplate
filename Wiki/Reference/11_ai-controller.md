# AI Controller — RTS Unit Template C++ Reference

*C++ Reference · Chapter 11 of 39 AI Controller*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/ai-controller

The unit AI controllers `AUnitControllerBase`, `ASpeakingUnitControllerBase`, `AHealingUnitController`, `AWorkerUnitControllerBase`, `ABuildingControllerBase` and `ACameraUnitController` were **removed in April 2026**. Their state machines (chase, attack, heal, resource gathering, building, casting) now run entirely in the Mass state processors (`UMainStateProcessor`, `UUnitStateProcessor` and the other processors under `Mass/States` and `Mass/Signals`, documented below). Units do not need an AI Controller.

---
