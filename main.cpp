#include <iostream>
#include "Demos.h"

using namespace std;

int main() {
    constexpr bool showVector        = false;
    constexpr bool showRaceCondition = false;
    constexpr bool showLinkedList    = false;
    constexpr bool showHeap          = false;
    constexpr bool showBinaryTree    = false;
    constexpr bool showAVLTree       = false;
    constexpr bool showBPlusTree     = true;
    constexpr bool showGraph         = true;
    constexpr bool showRTree         = true;
    constexpr bool showFileReadAudit = true;

    if (showVector)        DemoVector();
    if (showRaceCondition) DemoRaceCondition();
    if (showLinkedList)    DemoLinkedList();
    if (showHeap)          DemoHeap();
    if (showBinaryTree)    DemoBinaryTree();
    if (showAVLTree)       DemoAVLTree();
    if (showBPlusTree)     DemoBPlusTree();
    if (showGraph)         DemoGraph();
    if (showRTree)         DemoRTree();
    if (showFileReadAudit) DemoContainersFileRead();
    return 0;
}
