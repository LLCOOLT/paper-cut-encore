// What Paper Cut's iOS files (paper_cut/) ask of the game. Neither is reached yet: nothing here puts a picture into Photos
// (portIosSaveToPhotos) or watches the app for a room online (portIosLifecycleInit).
extern "C" void portShotPhotosDone(int) {}
extern "C" void portStateSyncBackground(int) {}
