# Flying the camera, and clips placed in the scene

Asked for by Deuzivan on 2026-12-30: move the camera in a more modular way, fly along the right axes for professional camera animations, and maybe place media in the 3D space.

**What was missing.** The camera could only go around one place at depth 0, and forward along its own sight. It could not turn where it stood, nor move along X, Y or Z on its own, and nobody could see where things were.

**The camera hangs on an arm.** Three numbers are new: the depth of the place the arm holds on to, and two turns of the camera at the end of the arm. With all of them at 0 it is the camera there was, so projects look as they did.

**Fly.** One pad flies, one lifts, one looks around. X, Y or Z alone can be chosen, along the axes of the camera or of the world. On the movie, one finger looks around, and two go ahead and aside.

**Map.** The scene from above, from the side and from the front: the layers, the camera with what it sees, and its way. The camera, what it aims at, and every layer can be dragged there.

**3D space, for every clip.** The same map, with the place in numbers, "Face camera" and "Bring here". On the movie, a clip follows the finger in the plane of the screen also when the camera looks from aside.

**Keyframes of a whole pose.** One diamond sets all numbers of a pose. Once one moves, the others that change get keyframes at the same moments. "Flow" makes the speed go on through the keyframes, as curves that never go past a value.

**Approaches considered.** A free camera with only a place and turns would be simpler, but orbits need an arm, and projects with orbits exist. A stick that flies while it is held feels more like a game, but does not stop where one wants; dragging does.

**Left out for now:** a camera that follows a layer by itself, recording a flight while the movie plays, and curved handles on the map.
