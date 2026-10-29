# sol2 v3.3.0 — copia locale con una modifica

File: `sol.hpp`, `config.hpp`, `forward.hpp` dagli asset della release
https://github.com/ThePhD/sol2/releases/tag/v3.3.0 (licenza MIT, in testa a ogni
file).

SHA-256 dei file originali scaricati:

- sol.hpp     e095a961a5189863745e6c101124fce944af991f3d4726a1e82c5b4a885a187f
- config.hpp  6c283673a16f0eeb3c56f8b8d72ccf7ed3f048816dbd2584ac58564c61315f02
- forward.hpp 8fc34d74e9b4b8baa381f5e6ab7b6f6b44114cd355c718505495943ff6b85740

Unica modifica, in `sol.hpp`, `optional<T&>::emplace`: la versione 3.3.0 chiama
`this->construct(...)`, che `optional<T&>` non ha; Clang recenti (qui Clang 23)
lo segnalano come errore anche se la funzione non viene mai usata. Il corpo
diventa:

    *this = nullopt;
    new (static_cast<void*>(this)) optional(std::in_place, std::forward<Args>(args)...);
    return **this;

come nella versione corretta a monte dopo la 3.3.0. `config.hpp` e `forward.hpp`
sono identici agli originali.

SHA-256 di `sol.hpp` dopo la modifica: f065e63fde49a08cb2f80ab434a807fc2d01d7856c2d1c6d1a4fa20d3fdfec7f
