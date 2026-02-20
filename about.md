# StructureSelector

WARNING: it is highly recommended that you do not select a large number of objects at once with this active. This includes undoing and redoing selection actions!!

This mod provides versatile, complex multiselect capabilities. While active, selecting an object will select surrounding objects based on certain criteria, intended to encompass large, complex, unlinked structures.

Key terminology:
- Seed: this is the object you select by hand.
- Skeleton: this is the collection of objects similar enough to the seed to be considered the framework of the structure(e.g. the backing blocks in a block design), which are added to the selection. Other objects are checked against these for proximity.
- Leaf: Objects close enough to the skeleton to be considered attached. These are added to the selection by default.
- Superiority: Objects in a building tab deemed 'superior' inherit this trait. A skeleton with a superior seed CANNOT extend itself to non-superior objects. This is useful when certain classes of objects are more likely to form frameworks for structures than others, e.g. blocks vs. glow.

With this in mind, it's clear that it's important to choose the seed carefully, as part of the backbone of your structure.

Happy selecting! \
scryingcircle