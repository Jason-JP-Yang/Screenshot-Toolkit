// The process that downloads the AI eraser's model, or moves it to another folder (--fetch-model), as the user, at
// background priority. Settings starts it, and the application starts it again at sign-in when one was cut short.
//
// The download goes into <file>.part beside where the model will be, a sparse file the model's size, in 64 MB ranges
// fetched four at a time from the pinned Hugging Face commit; <file>.part.done notes each range once it is on disk, so
// a pause, a lost connection, or a restart picks up where it left off. The whole file's SHA-256 must then match the
// pinned one, and only then does the file take its name and become this user's EraseModel. A range that fails waits
// 5 seconds, then 30, then 2 minutes, then 5 minutes each time. While plugged in, the PC stays awake for it.
#pragma once

namespace sstk {

int RunModelFetch();

}  // namespace sstk
