# Partie d'Ayman — ocsh

Fichiers à intégrer dans le projet commun :
- `code/vars.c` : table des variables, affectation et `export`.
- `code/expand.c` : expansion de `$VAR`, `${VAR}`, `$?`, `$!` et `$$`.
- `code/script.c` : exécution de scripts avec `if`, `for` et `while`.
- `tests/` : scripts de vérification.

## Intégration
1. Copier les trois fichiers C dans le dossier `code/` du projet.
2. Ajouter `vars.c`, `expand.c` et `script.c` à la compilation dans le Makefile.
3. Conserver les signatures du `shell.h` commun.
4. Dans `main.c`, appeler `run_script(argv[1])` lorsqu'un argument de script est fourni.
5. Dans `execute_line`, respecter l'ordre : `try_assignment` → `command_subst` → `expand_vars` → parsing.

Les commandes `say`, `newfile` et `test` doivent être disponibles dans le shell ou dans l'environnement de test.
