// SAMPLE TABLE. The real table is measured on the furniture of the bought map 'Beach City' and is not part of this repository.
// Every number and name below is a placeholder in the right form; put your own under the same file name in ../Measured. Without real rows nobody sits or stands at a door.
//   PALM_SEAT(Mesh, Bench, Height, FaceX, FaceY, Count, X0, Y0, X1, Y1, X2, Y2)
//       a chair (Bench 0) or a bench (1) by the name of its mesh, in cm and in the space of the mesh: the height of the seat, where the face goes, and up to three places
//   PALM_SEAT_DOOR(Part, Not, Nor)     meshes with Part in their name, and neither of the others, are doors of the ground floor
#ifndef PALM_SEAT
#define PALM_SEAT(Mesh, Bench, Height, FaceX, FaceY, Count, X0, Y0, X1, Y1, X2, Y2)
#endif
#ifndef PALM_SEAT_DOOR
#define PALM_SEAT_DOOR(Part, Not, Nor)
#endif
PALM_SEAT("SM_ExampleChair", 0, 45.f, 1.f, 0.f, 1, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f)
PALM_SEAT_DOOR("ExampleDoor", "ExampleGlass", "ExampleRoom")
#undef PALM_SEAT
#undef PALM_SEAT_DOOR
