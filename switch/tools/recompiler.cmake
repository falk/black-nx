# Override the pinned source explicitly with FETCHCONTENT_SOURCE_DIR_XBE_SDK.
include(FetchContent)
FetchContent_Declare(xbe_sdk GIT_REPOSITORY https://github.com/falk/XboxXBERecomp.git GIT_TAG fb55c73abf804862f1b4088b65fa02a460cb2897)
FetchContent_MakeAvailable(xbe_sdk)
