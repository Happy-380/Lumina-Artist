#ifndef __LUMINA_TRAIN_GUI_H__
#define __LUMINA_TRAIN_GUI_H__

namespace lumina {

// Start the Lumina-Train desktop UI. Blocks until the window is closed.
int run_training_gui();

// Render the training UI headlessly (no window) and return 0 on success.
int run_training_self_test(bool verbose);

}  // namespace lumina

#endif  // __LUMINA_TRAIN_GUI_H__
