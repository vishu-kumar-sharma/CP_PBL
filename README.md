# Smart Road Network

Streamlit app with a C++ routing backend for editing and analyzing a road network.

## Run Locally

```bash
python -m pip install -r requirements.txt
python -m streamlit run app.py
```

The app compiles `FINAL_CP_PROJECT.cpp` into `smart_network`/`smart_network.exe` automatically when the backend binary is missing or older than the source file.

## Streamlit Cloud

Use `app.py` as the entry point. `requirements.txt` installs the Python dependencies, and `packages.txt` installs `g++` so the C++ backend can be built during app startup.
