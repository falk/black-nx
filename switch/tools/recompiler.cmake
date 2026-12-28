# Override the pinned source explicitly with FETCHCONTENT_SOURCE_DIR_XBE_SDK.
include(FetchContent)
FetchContent_Declare(xbe_sdk GIT_REPOSITORY https://github.com/falk/XboxXBERecomp.git GIT_TAG b99719e598a04a216fadc22df800704d3f7c8bf8)
FetchContent_MakeAvailable(xbe_sdk)
