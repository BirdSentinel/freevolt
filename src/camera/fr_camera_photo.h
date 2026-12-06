#pragma once
namespace fr { class VulkanRenderer; }
long FrPhotoActive();
long FrPhotoAvailable();
void FrPhotoEnter();
void FrPhotoExit();
long FrPhotoUpdate();
void FrPhotoDraw();
void FrPhotoSave(fr::VulkanRenderer& renderer);
void FrPhotoTestAction(const char* action);
