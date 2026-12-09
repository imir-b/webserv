*This project has been created as part of the 42 curriculum by vbleskin, adeflers, ouben-sa.*
# WEBSERV
# Description

**Webserv** is a **HTTP server** written in C++98, developed as part of the 42 school curriculum.

The goal of this project is to understand how web servers work internally by implementing a functional HTTP server from scratch, using low-level network programming and non-blocking I/O.

The server handles incoming client connections, parses HTTP requests, processes them according to a configurable server setup, and sends appropriate HTTP responses.

The project focuses on:

- TCP/IP socket programming.
- HTTP/1.1 protocol implementation.
- Non-blocking I/O using poll().
- HTTP request parsing and response generation.
- Client connection management.
- File serving and uploads.
- Server configuration and virtual hosts.
- CGI execution.
- Error handling and resource management.

# Instructions

## 1. Compile the project:

### Available Makefile commands:
```
make        # Compile the project

make clean  # Remove object files

make fclean # Remove object files and executable

make re     # Rebuild the project
```
## 2. Running the server

The server accepts an optional configuration file as an argument.
```
./webserv [config_file]
```
### Example:
```
./webserv example.conf
```

# Configuration

The server uses a configuration file to define listening ports, server names, document roots, locations, and other HTTP-related settings.

## Example configuration:
```
nginx
server {
    listen 8080;
    server_name localhost;

    root ./www;
    index index.html;

    client_max_body_size 10M;

    error_page 404 /errors/404.html;

    location / {
        allowed_methods GET POST;
        autoindex off;
    }

    location /uploads/ {
        allowed_methods GET POST DELETE;
        upload_path ./uploads;
        autoindex on;
    }
}
```

The configuration syntax and supported directives depend on the implementation.


# Resources
https://bousk.developpez.com/cours/reseau-c++/TCP/01-premiers-pas/

https://www.rfc-editor.org/info/rfc9110/

https://nginx.org/en/docs/beginners_guide.html