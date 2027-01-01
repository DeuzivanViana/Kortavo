# Curved paths, and the speed along them

Asked for by Deuzivan on 2027-01-01: the camera still went in straight lines on the map after "Flow". Its way should go in curves, and its speed should be chosen for all keyframes or only between two.

**Path and speed are two things.** A keyframe has an easing, which says how fast a value goes to the next one, and now also a bend, which says where it goes through: sharp, round, or by two handles. Any easing fits any bend.

**Round keyframes ask their neighbours** (Catmull and Rom), and the easing "Flow" does too: it goes on through the keyframes and rests only at both ends. Nothing is worked out beforehand, so a keyframe that is moved or added later belongs to the same curve.

**A cut keeps the movement.** What depends on neighbours is written down as handles first, and the curves of the path and of the speed are divided where the cut is.

**Path and speed, a panel.** The button beside the keyframes of a camera, of 3D space and of Transform opens it: between two keyframes or for all, straight or curved, the curve of the speed with its handles, and the ready ones.

**Map.** The keyframes are dots to tap, and the one at the playhead has two handles that bend the way. They turn together, and are as long as their ways take, so that there is neither a corner nor a jump in speed.

**Not bent:** sizes and the lens, which could swing below nothing. Projects look as they did, because old keyframes are sharp.

**Left out for now:** handles that turn on their own, for a corner on purpose.
