/**
 * @file demo_hash.cpp
 * @ingroup demos
 * @brief HashTable y árbol de Merkle.
 */

#include "demo_utils.h"

void DemoHashTable() {
    cout << styled(" █ Pruebas para HashTable ").pure_black().bg_bright_yellow() << "\n\n";

    HashTable<HashTableTraits<std::string, TX>> htable;
    htable["a"] = 42;
    htable["b"] = 7;
    htable["c"] = 18;
    htable["la hermenéutica telúrica incáica"] = 9;

    cout << "HashTable usando operator<< (Printable):" << endl;
    cout << htable << endl << endl;

    cout << "Acceso con operator[]:" << endl;
    for (const auto& pair : htable) {
        auto key = pair.getValue().getKey();
        cout << "- Clave " << quoted(key) << ": " << htable[key] << endl;
    }
    cout << "Consultar si existe:" << endl;
    cout << "- contains('b'): " << (htable.contains("b") ? "true" : "false") << endl;
    cout << "- contains('z'): " << (htable.contains("z") ? "true" : "false") << endl << endl;

    // Prueba de persistencia (escritura en archivo y lectura con Readable)
    filesystem::path file_path = OUTPUT_DIR_PATH / "hashtable_test.txt";
    ofstream of(file_path , ios::trunc);
    of << htable << endl;
    of.close();

    HashTable<HashTableTraits<std::string, TX>> htable_restored;
    ifstream in(file_path );
    in >> htable_restored;
    in.close();

    PrintColored(cout, "HashTable leido desde archivo (Readable):", Color::Green);
    cout << htable_restored << endl;
    cout << "- Clave 'la hermenéutica telúrica incáica' restaurada: " 
         << htable_restored["la hermenéutica telúrica incáica"] << endl;
}

void DemoMerkleTree() {
    cout << "\n";
    cout << styled(" █ Pruebas para MerkleTree ").pure_black().bg_bright_yellow() << "\n\n";

    MerkleTree<> mtree;
    mtree.push_back("Tx0: Alice -> Bob 50 BTC", 0);
    mtree.push_back("Tx1: Bob -> Charlie 20 BTC", 1);
    mtree.push_back("Tx2: Charlie -> Dave 10 BTC", 2);
    mtree.push_back("Tx3: Dave -> Eve 5 BTC", 3);

    cout << "Cantidad de hojas: " << mtree.size() << endl;
    cout << "Altura del arbol:  " << mtree.height() << endl;
    cout << "Merkle Root Hash:  " << mtree.getRootHash() << endl << endl;

    cout << "Arbol Merkle usando operator<< (Printable - Recorrido In-Order):" << endl;
    cout << mtree << endl << endl;

    // Formateador inyectado por el cliente para pintar el árbol según sus roles semánticos
    auto merkle_painter = [](const std::string& text, MerkleRole role) {
        switch (role) {
            case MerkleRole::Root:      return styled(text.substr(0, 8)).bold().bright_green().str();
            case MerkleRole::Leaf:      return styled(text.substr(0, 8)).bold().bright_yellow().str();
            case MerkleRole::CloneLeaf: return styled(text.substr(0, 8)).dim().italic().str();
            case MerkleRole::Internal:  return styled(text.substr(0, 8)).dim().str();
            case MerkleRole::Data:      return styled("[" + text + "]").bright_cyan().str();
            case MerkleRole::CloneData: return styled("[" + text + " (copia)]").dim().italic().str();
        }
        return text;
    };

    cout << "Visualizacion del Merkle Tree (4 transacciones - Pintado por el Cliente):" << endl;
    mtree.draw(MerkleTreeLayout{merkle_painter}, ConsoleGraphRenderer(cout));
    cout << endl;

    // Recorrido Pre-Order mediante Euler Tour
    cout << "Recorrido Pre-Order sobre MerkleTree (.traverse<Order::PreOrder>()):" << endl;
    cout << "[";
    mtree.traverse<Order::PreOrder>().call([](const auto& node, ostream& os) {
        os << "(" << node.getValue() << ", ref=" << node.getRef() << ") ";
    }, cout);
    cout << "]" << endl << endl;

    // Generar y verificar Merkle Proof para la transacción 2
    size_t target_idx = 2;
    string target_tx = mtree.getData(target_idx);
    auto proof = mtree.getProof(target_idx);

    PrintColored(cout, "Generacion de Merkle Proof para hoja #" + to_string(target_idx) + ":", Color::Cyan);
    cout << "Dato original: " << quoted(target_tx) << endl;
    cout << "Hash de hoja:  " << mtree.getLeafHash(target_idx) << endl;
    cout << "Pasos en el camino de auditoria (audit path):" << endl;
    for (size_t i = 0; i < proof.size(); ++i) {
        cout << "  Nivel " << i + 1 << ": " << proof[i].getValue() << endl;
    }
    cout << endl;

    // Verificación con datos auténticos
    bool valid = MerkleTree<>::verify(target_tx, proof, mtree.getRootHash());
    cout << "Verificacion con dato autentico: ";
    if (valid) {
        PrintColored(cout, "VALIDA (Integridad confirmada)", Color::Green);
    } else {
        PrintColored(cout, "INVALIDA", Color::Red);
    }
    cout << endl;

    // Verificación con datos manipulados / alterados
    string forged_tx = "Tx2: Charlie -> Dave 9999 BTC";
    bool forged_valid = MerkleTree<>::verify(forged_tx, proof, mtree.getRootHash());
    cout << "Verificacion con dato falsificado (" << quoted(forged_tx) << "): ";
    if (!forged_valid) {
        PrintColored(cout, "RECHAZADA (Ataque detectado con exito)", Color::Green);
    } else {
        PrintColored(cout, "FALLO DE SEGURIDAD", Color::Red);
    }
    cout << endl;

    // Actualización de una hoja y verificación de cambio en la raíz
    string old_root = mtree.getRootHash();
    cout << "Actualizando hoja #" << target_idx << "..." << endl;
    mtree.update(target_idx, "Tx2: Charlie -> Dave 15 BTC");
    string new_root = mtree.getRootHash();
    cout << "Raiz anterior: " << old_root << endl;
    cout << "Nueva raiz:    " << new_root << endl;
    cout << "¿Raices distintas? " << (old_root != new_root ? "Si (Propagacion correcta)" : "No") << endl;

    cout << "\nVisualizacion tras actualizar hoja #2 (nueva raiz propagada - Pintado por el Cliente):" << endl;
    mtree.draw(MerkleTreeLayout{merkle_painter}, ConsoleGraphRenderer(cout));
    cout << endl;

    // La prueba anterior ya no debe ser válida para la nueva raíz
    bool old_proof_on_new_root = MerkleTree<>::verify(target_tx, proof, new_root);
    cout << "¿Prueba vieja valida en nueva raiz? " 
         << (old_proof_on_new_root ? "Si" : "No (Correcto, estado invalidado)") << endl << endl;

    // Prueba de número impar de transacciones (duplicación balanceada)
    PrintColored(cout, "Prueba con cantidad impar de transacciones (5 hojas):", Color::Cyan);
    mtree.push_back("Tx4: Eve -> Frank 1 BTC", 4);
    cout << "Cantidad de hojas: " << mtree.size() << endl;
    cout << "Altura del arbol:  " << mtree.height() << endl;
    cout << "Nueva Merkle Root: " << mtree.getRootHash() << endl;

    auto proof_odd = mtree.getProof(4);
    bool valid_odd = MerkleTree<>::verify(mtree.getData(4), proof_odd, mtree.getRootHash());
    cout << "Verificacion de hoja impar (#4): " 
         << (valid_odd ? "VALIDA (OK)" : "INVALIDA") << endl;

    cout << "\nVisualizacion con 5 transacciones (Layout Puro sin Pintar - Texto Plano):" << endl;
    mtree.draw(MerkleTreeLayout{}, ConsoleGraphRenderer(cout));
    cout << endl;

    cout << "Visualizacion con 5 transacciones (Pintado por el Cliente con Roles Semanticos):" << endl;
    mtree.draw(MerkleTreeLayout{merkle_painter}, ConsoleGraphRenderer(cout));
    cout << endl;

    cout << "Visualizacion con Paleta Alternativa inyectada por el Cliente:" << endl;
    mtree.draw(
        MerkleTreeLayout{[](const std::string& text, MerkleRole role) {
            switch (role) {
                case MerkleRole::Root:      return styled(text.substr(0, 8)).bold().bright_magenta().str();
                case MerkleRole::Leaf:      return styled(text.substr(0, 8)).bold().bright_cyan().str();
                case MerkleRole::CloneLeaf: return styled(text.substr(0, 8)).dim().italic().str();
                case MerkleRole::Internal:  return styled(text.substr(0, 8)).dim().str();
                case MerkleRole::Data:      return styled("<" + text + ">").bright_yellow().bold().str();
                case MerkleRole::CloneData: return styled("<" + text + " [DUP]>").dim().italic().str();
            }
            return text;
        }},
        ConsoleGraphRenderer(cout)
    );
    cout << endl;

    // Prueba de persistencia (escritura en archivo y lectura con reconstrucción exacta)
    filesystem::path merkle_path = OUTPUT_DIR_PATH / "merkle_test.txt";
    ofstream mof(merkle_path, ios::trunc);
    mof << mtree << endl;
    mof.close();

    MerkleTree<> mtree_restored;
    ifstream min(merkle_path);
    min >> mtree_restored;
    min.close();

    PrintColored(cout, "MerkleTree leido desde archivo (Persistencia):", Color::Green);
    cout << mtree_restored << endl;
    cout << "- Merkle Root original:   " << mtree.getRootHash() << endl;
    cout << "- Merkle Root restaurada: " << mtree_restored.getRootHash()
         << (mtree.getRootHash() == mtree_restored.getRootHash() ? " (IDENTICAS)" : " (DIFERENTES)")
         << endl;
}
